// =====================================================================
//  link_wifi.cpp — le credenziali del WiFi dall'hub ai nodi (2026-12-12)
//
//  Un messaggio suo, LINK_MSG_WIFI, perche' in un link_message_t SSID e
//  password non ci stanno. Cifrato AES-128-GCM con una chiave condivisa
//  (Link_SetKey): ESP-NOW qui non e' cifrato, e una password del WiFi in
//  chiaro la legge chiunque ascolti sul canale. Il tag GCM fa anche da
//  controllo d'integrita': credenziali storpiate non arrivano mai all'app.
//
//  Quando mandarle lo decide l'IMPRONTA: i primi 4 byte di
//  HMAC-SHA256(chiave, ssid 0x00 password). Il nodo la mette nella sua
//  CONFIG_REQ (Link_CfgReqSetExt) e l'hub, se non coincide con quella delle
//  credenziali che usa lui, le manda prima della risposta. Un'impronta e non
//  un contatore: funziona da subito con credenziali seminate da secrets.h su
//  entrambi i lati, e senza chiave non permette di provare password.
//
//  Contratto completo in EspNowLink.h.
// =====================================================================
#include "EspNowLink.h"
#include "link_peer.h"

#include <Arduino.h>
#include <string.h>
#include <esp_now.h>
#include <esp_random.h>
#include "mbedtls/gcm.h"
#include "mbedtls/md.h"

static uint8_t      s_key[16];
static bool         s_key_ok = false;
static portMUX_TYPE s_wifi_mux = portMUX_INITIALIZER_UNLOCKED;

// Lato hub: le credenziali da distribuire e la loro impronta.
static char     s_hub_ssid[LINK_WIFI_SSID_LEN] = "";
static char     s_hub_pass[LINK_WIFI_PASS_LEN] = "";
static uint32_t s_hub_impronta = 0;

// Lato nodo: l'ultimo messaggio arrivato, ancora cifrato. Lo decifra
// Link_Node_TakeWifi() dal loop(): nel callback della radio niente crypto.
static link_wifi_msg_t s_rx;
static bool            s_rx_ok = false;

void Link_SetKey(const uint8_t key[16])
{
    portENTER_CRITICAL(&s_wifi_mux);
    if (key) { memcpy(s_key, key, 16); s_key_ok = true; }
    else     { memset(s_key, 0, 16);   s_key_ok = false; }
    portEXIT_CRITICAL(&s_wifi_mux);
}

bool Link_HasKey(void) { return s_key_ok; }

static void chiave_copia(uint8_t out[16])
{
    portENTER_CRITICAL(&s_wifi_mux);
    memcpy(out, s_key, 16);
    portEXIT_CRITICAL(&s_wifi_mux);
}

uint32_t Link_WifiImpronta(const char *ssid, const char *pass)
{
    if (!s_key_ok || ssid == nullptr || ssid[0] == '\0') return 0;
    if (pass == nullptr) pass = "";
    uint8_t key[16];
    chiave_copia(key);
    uint8_t mac[32];
    mbedtls_md_context_t ctx;
    mbedtls_md_init(&ctx);
    const mbedtls_md_info_t *info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    uint32_t r = 0;
    if (mbedtls_md_setup(&ctx, info, 1) == 0 &&
        mbedtls_md_hmac_starts(&ctx, key, sizeof(key)) == 0) {
        const uint8_t zero = 0;
        mbedtls_md_hmac_update(&ctx, (const uint8_t *)ssid, strlen(ssid));
        mbedtls_md_hmac_update(&ctx, &zero, 1);
        mbedtls_md_hmac_update(&ctx, (const uint8_t *)pass, strlen(pass));
        if (mbedtls_md_hmac_finish(&ctx, mac) == 0) {
            r = (uint32_t)mac[0] | ((uint32_t)mac[1] << 8) | ((uint32_t)mac[2] << 16) | ((uint32_t)mac[3] << 24);
            if (r == 0) r = 1;   // 0 vuol dire "nessuna impronta"
        }
    }
    mbedtls_md_free(&ctx);
    memset(key, 0, sizeof(key));
    return r;
}

// --- la richiesta estesa ----------------------------------------------------
void Link_CfgReqSetExt(link_message_t *req, uint32_t impronta, uint8_t fw)
{
    if (req == nullptr) return;
    memset(req->name, 0, LINK_NAME_LEN);
    req->name[0] = (char)(impronta & 0xFF);
    req->name[1] = (char)((impronta >> 8) & 0xFF);
    req->name[2] = (char)((impronta >> 16) & 0xFF);
    req->name[3] = (char)((impronta >> 24) & 0xFF);
    req->name[4] = (char)fw;
    req->battery_mv |= LINK_CFG_SA_WIFI;
}

bool Link_CfgReqGetExt(const link_message_t *req, uint32_t *impronta, uint8_t *fw)
{
    if (req == nullptr || !(req->battery_mv & LINK_CFG_SA_WIFI)) return false;
    const uint8_t *n = (const uint8_t *)req->name;
    if (impronta) *impronta = (uint32_t)n[0] | ((uint32_t)n[1] << 8) | ((uint32_t)n[2] << 16) | ((uint32_t)n[3] << 24);
    if (fw) *fw = n[4];
    return true;
}

// --- cifratura --------------------------------------------------------------
// In chiaro: ssid[33] + pass[65]. AAD = i tre byte d'intestazione, cosi' un
// messaggio non si ritarga come un altro tipo o un'altra versione.
static bool cifra(const char *ssid, const char *pass, link_wifi_msg_t *m)
{
    uint8_t key[16];
    chiave_copia(key);
    uint8_t chiaro[LINK_WIFI_SSID_LEN + LINK_WIFI_PASS_LEN] = {0};
    strncpy((char *)chiaro, ssid, LINK_WIFI_SSID_LEN - 1);
    strncpy((char *)chiaro + LINK_WIFI_SSID_LEN, pass, LINK_WIFI_PASS_LEN - 1);
    m->protocol_version = LINK_PROTOCOL_VERSION;
    m->msg_type = LINK_MSG_WIFI;
    m->node_type = LINK_NODE_HUB;
    esp_fill_random(m->nonce, sizeof(m->nonce));
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int e = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 128);
    if (e == 0) e = mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, sizeof(chiaro),
                                             m->nonce, sizeof(m->nonce), (const uint8_t *)m, 3,
                                             chiaro, m->cifrato, sizeof(m->tag), m->tag);
    mbedtls_gcm_free(&g);
    memset(chiaro, 0, sizeof(chiaro));
    memset(key, 0, sizeof(key));
    return e == 0;
}

static bool decifra(const link_wifi_msg_t *m, char ssid[LINK_WIFI_SSID_LEN], char pass[LINK_WIFI_PASS_LEN])
{
    uint8_t key[16];
    chiave_copia(key);
    uint8_t chiaro[LINK_WIFI_SSID_LEN + LINK_WIFI_PASS_LEN];
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    int e = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 128);
    if (e == 0) e = mbedtls_gcm_auth_decrypt(&g, sizeof(chiaro), m->nonce, sizeof(m->nonce),
                                            (const uint8_t *)m, 3, m->tag, sizeof(m->tag),
                                            m->cifrato, chiaro);
    mbedtls_gcm_free(&g);
    memset(key, 0, sizeof(key));
    if (e != 0) { memset(chiaro, 0, sizeof(chiaro)); return false; }
    memcpy(ssid, chiaro, LINK_WIFI_SSID_LEN);
    memcpy(pass, chiaro + LINK_WIFI_SSID_LEN, LINK_WIFI_PASS_LEN);
    ssid[LINK_WIFI_SSID_LEN - 1] = '\0';
    pass[LINK_WIFI_PASS_LEN - 1] = '\0';
    memset(chiaro, 0, sizeof(chiaro));
    return ssid[0] != '\0';
}

// --- lato hub -------------------------------------------------------------
bool Link_Hub_SetWifi(const char *ssid, const char *pass)
{
    if (ssid == nullptr) ssid = "";
    if (pass == nullptr) pass = "";
    if (strlen(ssid) >= LINK_WIFI_SSID_LEN || strlen(pass) >= LINK_WIFI_PASS_LEN) return false;
    const uint32_t imp = Link_WifiImpronta(ssid, pass);   // 0 senza chiave o senza SSID
    portENTER_CRITICAL(&s_wifi_mux);
    strncpy(s_hub_ssid, ssid, LINK_WIFI_SSID_LEN - 1);
    strncpy(s_hub_pass, pass, LINK_WIFI_PASS_LEN - 1);
    s_hub_impronta = imp;
    portEXIT_CRITICAL(&s_wifi_mux);
    return imp != 0;
}

uint32_t Link_Hub_WifiImpronta(void) { return s_hub_impronta; }

// Dal task dell'auto-risposta (o dal loop() se l'auto-risposta e' spenta):
// manda le credenziali se il nodo le sa ricevere e la sua impronta e' un'altra.
// Un tentativo, come la risposta: se si perde, il nodo richiedera'.
bool link_hub_wifi_if_needed(const uint8_t mac[6], uint16_t flags, uint32_t impronta_nodo)
{
    if (!(flags & LINK_CFG_SA_WIFI) || !s_key_ok) return false;
    char ssid[LINK_WIFI_SSID_LEN], pass[LINK_WIFI_PASS_LEN];
    uint32_t imp;
    portENTER_CRITICAL(&s_wifi_mux);
    imp = s_hub_impronta;
    memcpy(ssid, s_hub_ssid, sizeof(ssid));
    memcpy(pass, s_hub_pass, sizeof(pass));
    portEXIT_CRITICAL(&s_wifi_mux);
    bool inviato = false;
    if (imp != 0 && imp != impronta_nodo) {
        link_wifi_msg_t m;
        if (cifra(ssid, pass, &m))
            inviato = esp_now_send(mac, (const uint8_t *)&m, sizeof(m)) == ESP_OK;
    }
    memset(pass, 0, sizeof(pass));
    return inviato;
}

bool Link_Hub_SendWifiIfNeeded(const uint8_t mac[6], const link_message_t *req)
{
    uint32_t imp = 0;
    if (mac == nullptr || !Link_CfgReqGetExt(req, &imp, nullptr)) return false;
    return link_hub_wifi_if_needed(mac, req->battery_mv, imp);
}

// --- lato nodo --------------------------------------------------------------
// Dal callback della radio: solo una copia.
void link_node_on_wifi(const uint8_t *data, int len)
{
    if (len != (int)sizeof(link_wifi_msg_t)) return;
    portENTER_CRITICAL(&s_wifi_mux);
    memcpy(&s_rx, data, sizeof(s_rx));
    s_rx_ok = true;
    portEXIT_CRITICAL(&s_wifi_mux);
}

bool Link_Node_TakeWifi(char ssid[LINK_WIFI_SSID_LEN], char pass[LINK_WIFI_PASS_LEN])
{
    if (ssid == nullptr || pass == nullptr || !s_key_ok) return false;
    link_wifi_msg_t m;
    bool arrivato = false;
    portENTER_CRITICAL(&s_wifi_mux);
    if (s_rx_ok) { m = s_rx; s_rx_ok = false; arrivato = true; }
    portEXIT_CRITICAL(&s_wifi_mux);
    if (!arrivato) return false;
    return decifra(&m, ssid, pass);
}
