/**
 * link_node.cpp
 *
 * Ruolo nodo/periferica: annuncia HELLO in broadcast finche' non associato,
 * impara il MAC dell'hub dal WELCOME (via il proprio onNewPeer, simmetrico a
 * quello dell'hub — vedi la nota in EspNowLink.h sulla scoperta
 * bidirezionale), poi invia DATA in unicast.
 */

#include "link_peer.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <string.h>

#define LINK_HELLO_INTERVAL_MS 2000

static uint32_t s_hello_ok = 0;   // HELLO accettati dal driver
static uint32_t s_hello_ko = 0;   // HELLO rifiutati: lo stack ESP-NOW non e' vivo

static LinkPeer *s_broadcast_peer = nullptr;
static LinkPeer *s_hub_peer = nullptr;
static bool s_paired = false;

// Ultimo DATA timbrato e spedito, conservato per poterlo rimandare tale e
// quale su un altro canale (vedi Link_Node_ResendLast).
static link_message_t s_last_data = {};
static bool s_has_last = false;
static uint32_t s_last_hello_ms = 0;
static uint32_t s_seq = 0;         // solo i DATA: e' la numerazione che l'hub usa per contare i persi
static uint32_t s_hello_seq = 0;   // gli HELLO, a parte (vedi Link_Node_Poll)

// La risposta dell'hub a una CONFIG_REQ: la copia il task del driver WiFi, la
// aspetta Link_Node_RequestConfig() sul loop(). Semaforo e non un bool, per
// la stessa ragione di sendReliable(): visibilita' fra core.
static SemaphoreHandle_t s_cmd_sem = nullptr;
static portMUX_TYPE      s_cmd_mux = portMUX_INITIALIZER_UNLOCKED;
static link_message_t    s_cmd = {};

void link_node_on_command(const link_message_t *msg)
{
    portENTER_CRITICAL(&s_cmd_mux);
    s_cmd = *msg;
    portEXIT_CRITICAL(&s_cmd_mux);
    if (s_cmd_sem) xSemaphoreGive(s_cmd_sem);
}

static void node_on_new_peer(const esp_now_recv_info_t *info, const uint8_t *data, int len, void *arg)
{
    if (s_paired) {
        return;   // gia' associato: non ci si "ri-accoppia" con un secondo hub
    }

    link_message_t msg;
    if (!link_parse_message(data, len, &msg)) {
        return;
    }
    if (msg.msg_type != LINK_MSG_WELCOME || msg.node_type != LINK_NODE_HUB) {
        return;
    }

    LinkPeer *hub = new LinkPeer(info->src_addr, g_link_channel);
    if (!hub->addPeer()) {
        delete hub;
        return;
    }
    s_hub_peer = hub;
    s_paired = true;
    link_notify_app(info->src_addr, &msg);
}

void link_node_start(void)
{
    if (s_cmd_sem == nullptr) s_cmd_sem = xSemaphoreCreateBinary();   // anche dopo Link_Node_Restart()
    s_broadcast_peer = new LinkPeer(ESP_NOW.BROADCAST_ADDR, g_link_channel);
    s_broadcast_peer->addPeer();
    ESP_NOW.onNewPeer(node_on_new_peer, nullptr);
}

void Link_Node_Poll(void)
{
    if (s_paired || s_broadcast_peer == nullptr) {
        return;
    }
    uint32_t now = millis();
    if (now - s_last_hello_ms < LINK_HELLO_INTERVAL_MS) {
        return;
    }
    s_last_hello_ms = now;

    link_message_t hello = {};
    hello.protocol_version = LINK_PROTOCOL_VERSION;
    hello.msg_type = LINK_MSG_HELLO;
    hello.node_type = g_link_self_type;
    strncpy(hello.name, g_link_self_name, LINK_NAME_LEN - 1);
    // Gli HELLO hanno un contatore LORO e non toccano s_seq (2026-12-16).
    // Fino al nodo v33 consumavano il seq dei DATA: un nodo rimasto 26 minuti
    // a cercare l'hub (un HELLO ogni 2 s) ricompariva con il seq avanti di
    // ~800, e l'hub — che conta i buchi sul seq dei DATA — scriveva "794
    // persi" (un nodo C3, 14/12) per pacchetti che non erano mai esistiti.
    // L'hub il seq di un HELLO non lo legge.
    hello.seq = s_hello_seq++;
    // L'esito si conta: fino al 2026-12 si buttava, e un nodo i cui HELLO non
    // partivano nemmeno era indistinguibile da uno che l'hub non sente. Un
    // broadcast non ha ACK, quindi "inviato" vuol dire solo "accettato dal
    // driver" — ma e' proprio quello che serve: dice se lo stack ESP-NOW e'
    // ancora vivo.
    if (s_broadcast_peer->sendMessage(hello)) s_hello_ok++;
    else                                      s_hello_ko++;
}

void Link_Node_HelloStats(uint32_t *ok, uint32_t *ko)
{
    if (ok) *ok = s_hello_ok;
    if (ko) *ko = s_hello_ko;
}

bool Link_Node_Restart(void)
{
    // Smonta e rimonta ESP-NOW da capo, come fa il nodo a batteria ad ogni
    // risveglio. Esiste per il nodo che resta SEMPRE acceso: lui ESP-NOW lo
    // inizializza una volta sola al boot, e se quello stato si rompe nessuno
    // lo rifa' piu'. Visto il 2026-11-30 dopo un blackout: il nodo a muro e'
    // rimasto 12 ore "in cerca dell'hub" sul canale giusto, con l'hub che lo
    // conosceva, e solo staccargli la corrente l'ha fatto rientrare.
    //
    // end() PRIMA di toccare gli oggetti: dopo esp_now_deinit() il driver non
    // chiama piu' i callback, quindi node_on_new_peer() non puo' scrivere
    // s_hub_peer mentre lo si cancella. end() toglie anche i peer dal registro
    // del driver e da quello del wrapper (added = false), quindi delete non
    // lascia puntatori appesi in _esp_now_peers[].
    ESP_NOW.end();
    delete s_hub_peer;
    s_hub_peer = nullptr;
    delete s_broadcast_peer;
    s_broadcast_peer = nullptr;
    s_paired = false;
    s_has_last = false;          // l'ultimo DATA era per un'associazione che non c'e' piu'
    s_last_hello_ms = 0;         // il primo HELLO parte subito, non fra 2 s
    // s_seq NON si azzera: l'hub conta i buchi sul seq, e ripartire da zero
    // senza un riavvio vero gli farebbe vedere un "seq assurdo".

    // Il canale: se la radio e' connessa a un AP si segue quello (0 = corrente),
    // che e' lo stato in cui il nodo sarebbe nato se il WiFi ci fosse stato
    // al boot. Senza AP resta quello di prima.
    if (WiFi.status() == WL_CONNECTED) {
        g_link_channel = ESPNOW_LINK_CHANNEL_CURRENT;
    }

    if (!ESP_NOW.begin()) {
        return false;
    }
    if (g_link_channel != ESPNOW_LINK_CHANNEL_CURRENT) {
        esp_wifi_set_channel(g_link_channel, WIFI_SECOND_CHAN_NONE);
    }
    link_node_start();
    return true;
}

bool Link_Node_IsPaired(void)
{
    return s_paired;
}

void Link_Node_SetSeq(uint32_t seq)
{
    s_seq = seq;
}

uint32_t Link_Node_GetSeq(void)
{
    return s_seq;
}

bool Link_Node_ResumeWithHub(const uint8_t mac[6])
{
    if (mac == nullptr || s_paired) {
        return false;
    }

    LinkPeer *hub = new LinkPeer(mac, g_link_channel);
    if (!hub->addPeer()) {
        delete hub;
        return false;
    }

    // Nessun WELCOME da aspettare: si dichiara l'associazione e si passa ai
    // DATA.
    //
    // ATTENZIONE al seq: vive in RAM, quindi qui varrebbe zero ad ogni
    // risveglio - e l'hub scarta un DATA con seq uguale all'ultimo visto.
    // Chi si risveglia da deep sleep DEVE rimetterlo con Link_Node_SetSeq()
    // dopo questa chiamata, o si fa sentire una volta sola e poi mai piu'.
    s_hub_peer = hub;
    s_paired = true;
    return true;
}

bool Link_Node_SendData(link_message_t *msg)
{
    if (!s_paired || s_hub_peer == nullptr || msg == nullptr) {
        return false;
    }
    msg->protocol_version = LINK_PROTOCOL_VERSION;
    msg->msg_type = LINK_MSG_DATA;
    msg->node_type = g_link_self_type;
    strncpy(msg->name, g_link_self_name, LINK_NAME_LEN - 1);
    msg->name[LINK_NAME_LEN - 1] = '\0';
    msg->seq = s_seq++;
    s_last_data = *msg;      // per Link_Node_ResendLast(): stesso seq, altro canale
    s_has_last  = true;
    return s_hub_peer->sendReliable(*msg);
}

int Link_Node_RequestConfig(link_message_t *req, link_message_t *reply_out,
                            uint32_t timeout_ms, uint32_t *latency_ms_out)
{
    if (!s_paired || s_hub_peer == nullptr || req == nullptr || s_cmd_sem == nullptr) {
        return -1;
    }
    req->protocol_version = LINK_PROTOCOL_VERSION;
    req->msg_type = LINK_MSG_CONFIG_REQ;
    req->node_type = g_link_self_type;
    // Il nome si mette solo se il chiamante non ha messo l'estensione delle
    // credenziali (LINK_CFG_SA_WIFI, vedi EspNowLink.h): li' name e' suo.
    if (!(req->battery_mv & LINK_CFG_SA_WIFI)) {
        strncpy(req->name, g_link_self_name, LINK_NAME_LEN - 1);
        req->name[LINK_NAME_LEN - 1] = '\0';
    }
    // Il seq lo mette il chiamante (la revisione applicata) e s_seq non si
    // tocca: vedi EspNowLink.h.

    xSemaphoreTake(s_cmd_sem, 0);   // un COMMAND vecchio non e' la risposta a questa
    const uint32_t t0 = millis();
    // Due tentativi brevi: la richiesta e' piccola e l'hub e' sveglio; il
    // tempo che conta e' quello dopo, l'attesa della risposta.
    if (!s_hub_peer->sendReliable(*req, 2, 150)) {
        return -1;
    }
    if (xSemaphoreTake(s_cmd_sem, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        return 0;
    }
    if (latency_ms_out) *latency_ms_out = millis() - t0;
    if (reply_out) {
        portENTER_CRITICAL(&s_cmd_mux);
        *reply_out = s_cmd;
        portEXIT_CRITICAL(&s_cmd_mux);
    }
    return 1;
}

bool Link_Node_ResendLast(int max_attempts, uint32_t ack_timeout_ms)
{
    if (!s_has_last || !s_paired || s_hub_peer == nullptr) {
        return false;
    }
    // Volutamente NON si tocca s_seq: e' lo stesso messaggio, mandato altrove.
    return s_hub_peer->sendReliable(s_last_data, max_attempts, ack_timeout_ms);
}
