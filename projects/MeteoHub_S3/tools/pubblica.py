#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Compila, firma e pubblica il firmware dell'hub per l'aggiornamento automatico
(aggiorna.h, voce 47 del backlog).

    python tools/pubblica.py --prova                 # tutto tranne la pubblicazione
    python tools/pubblica.py                         # variante hub-pannello
    python tools/pubblica.py --varianti hub-pannello,hub-senza
    python tools/pubblica.py --guasto                # SOLO per provare il rollback
    python tools/pubblica.py --varianti "" --nodi tutti          # solo i nodi (v100, voce 48)
    python tools/pubblica.py --varianti "" --nodi meteonode-xiao-c3 --guasto

I NODI (MeteoNode_C3 v29, voce 48): stesso manifest, una voce per scheda
("meteonode-xiao-c3", "meteonode-doit"), con la versione presa da FW_VERSION
di MeteoNode_C3.ino e i .bin in una release a parte ("nodo-vNN": i numeri dei
nodi e dell'hub sono serie diverse). Si compilano SENZA secrets.h come l'hub,
e si controlla che la chiave pubblica del nodo (aggiorna_chiave.h) sia la
stessa dell'hub. Gli hub scaricano i .bin dei nodi sulla SD e li servono in
LAN; la firma la verifica il nodo.

COSA FA, IN ORDINE, e perche' in quest'ordine:

 1. legge FW_VERSION dal .ino: e' il numero che gli hub confrontano col
    proprio, quindi va alzato a ogni pubblicazione (si rifiuta un numero non
    piu' alto di quello gia' pubblicato per la stessa variante);
 2. copia lo sketch in una cartella temporanea SENZA secrets.h e compila
    ogni variante con i suoi flag: il .bin pubblico non deve contenere
    credenziali (dalla v84 vivono nella NVS di ogni scheda);
 3. CERCA nei .bin i valori di secrets.h (SSID, password): se ne trova uno si
    ferma. E' la stessa regola del repo pubblico, controllata invece che
    ricordata;
 4. carica i .bin in una Release di DanieleDeGan/meteohub-firmware;
 5. SOLO DOPO aggiorna manifest.json, lo firma (ECDSA P-256, chiave privata in
    ~/.meteohub/firma_privata.pem) e lo pubblica: un manifest che punta a un
    file non ancora caricato farebbe fallire gli hub che lo leggono in quel
    momento. La firma si verifica con la chiave pubblica DEL FIRMWARE
    (aggiorna_chiave.h) prima di pubblicare: se le due chiavi non sono la
    stessa coppia, gli hub rifiuterebbero tutto.
 6. rilegge il manifest da GitHub Pages finche' non e' quello nuovo.

La firma copre i BYTE ESATTI di manifest.json: per questo il repo dei
firmware ha `.gitattributes` con `* -text`, o git su Windows potrebbe
cambiare gli a capo e invalidarla.
"""

import argparse
import base64
import datetime
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec

QUI = os.path.dirname(os.path.abspath(__file__))
SKETCH = os.path.normpath(os.path.join(QUI, '..'))
RADICE = os.path.normpath(os.path.join(SKETCH, '..', '..'))
CLI = r'C:\Program Files\Arduino CLI\arduino-cli.exe'
if not os.path.exists(CLI):
    CLI = 'arduino-cli'
FQBN = 'esp32:esp32:XIAO_ESP32S3:PSRAM=opi,PartitionScheme=default_8MB'
REPO = 'DanieleDeGan/meteohub-firmware'
PAGES = 'https://danieledegan.github.io/meteohub-firmware/'
CASA = os.path.join(os.path.expanduser('~'), '.meteohub')
LAVORO = os.path.join(CASA, 'meteohub-firmware')
CHIAVE = os.path.join(CASA, 'firma_privata.pem')
# Sorgenti e build in cartelle FISSE, non temporanee: arduino-cli tiene la
# cache per percorso, e in una cartella nuova ricompila da zero anche il core
# ESP32 e tutte le librerie (cinque minuti e piu' per variante, misurato il
# 2026-12-12). Cosi' dalla seconda pubblicazione si rifanno solo i file
# cambiati. La copia dei sorgenti si rifa' ogni volta, sempre SENZA secrets.h.
SORGENTI = os.path.join(CASA, 'sorgenti', 'MeteoHub_S3')
BUILD = os.path.join(CASA, 'build')

# Stessi flag e stessa regola di HUB_VARIANTE_ID in variante.h.
SKETCH_NODO = os.path.normpath(os.path.join(SKETCH, '..', 'MeteoNode_C3'))
SORGENTI_NODO = os.path.join(CASA, 'sorgenti', 'MeteoNode_C3')
NODI = {
    'meteonode-xiao-c3': 'esp32:esp32:XIAO_ESP32C3:PartitionScheme=min_spiffs',
    'meteonode-doit':    'esp32:esp32:esp32doit-devkit-v1',
}

VARIANTI = {
    'hub-pannello':       [],
    'hub-senza':          ['-DHUB_SENZA_PANNELLO=1'],
    'hub-pannello-sdext': ['-DHUB_PIN_SD_CS=43'],
    'hub-senza-sdext':    ['-DHUB_SENZA_PANNELLO=1', '-DHUB_PIN_SD_CS=43'],
}


def esegui(cmd, cwd=None, cattura=False):
    r = subprocess.run(cmd, cwd=cwd, capture_output=cattura, text=True)
    if r.returncode != 0:
        if cattura:
            sys.stderr.write(r.stdout + r.stderr)
        sys.exit('comando fallito: ' + ' '.join(cmd))
    return r.stdout if cattura else ''


def versione_firmware(sketch=None, nome='MeteoHub_S3.ino'):
    ino = open(os.path.join(sketch or SKETCH, nome), encoding='utf-8').read()
    m = re.search(r'FW_VERSION\[\]\s*=\s*"(v(\d+))"', ino)
    if not m:
        sys.exit('FW_VERSION non trovata nel .ino')
    return m.group(1), int(m.group(2))


def segreti():
    """I valori di secrets.h (dell'hub E dei nodi) che non devono MAI finire in
    un .bin pubblico."""
    out = []
    for sk in (SKETCH, SKETCH_NODO):
        out += segreti_di(os.path.join(sk, 'secrets.h'))
    return out


def segreti_di(p):
    if not os.path.exists(p):
        return []
    s = open(p, encoding='utf-8').read()
    out = []
    for nome, minimo in (('WIFI_SSID', 3), ('WIFI_PASSWORD', 4), ('OTA_PASSWORD', 8), ('WEB_PASS', 8),
                         ('ESPNOW_KEY', 32)):
        m = re.search(r'#define\s+%s\s+"([^"]*)"' % nome, s)
        if m and len(m.group(1)) >= minimo:
            out.append((nome, m.group(1).encode()))
    return out


def pem_di(sketch):
    h = open(os.path.join(sketch, 'aggiorna_chiave.h'), encoding='utf-8').read()
    righe = re.findall(r'"([^"]*)\\n"', h)
    return ('\n'.join(righe) + '\n').encode()


def chiave_pubblica_firmware():
    return serialization.load_pem_public_key(pem_di(SKETCH))


def compila(variante, extra):
    nodo = variante in NODI
    src = SORGENTI_NODO if nodo else SORGENTI
    # Una cartella per variante E per insieme di flag: cambiare i flag nella
    # stessa cartella lascerebbe oggetti compilati con quelli vecchi.
    build = os.path.join(BUILD, variante + ('-guasto' if extra else ''))
    flag = ' '.join(([] if nodo else VARIANTI[variante]) + extra)
    cmd = [CLI, 'compile', '--fqbn', NODI[variante] if nodo else FQBN,
           '--libraries', os.path.join(RADICE, 'libraries'), '--build-path', build]
    if flag:
        cmd += ['--build-property', 'compiler.cpp.extra_flags=' + flag]
    cmd.append(src)
    print('  compilo %s %s' % (variante, flag))
    esegui(cmd, cattura=True)
    return os.path.join(build, ('MeteoNode_C3' if nodo else 'MeteoHub_S3') + '.ino.bin')


def prepara_lavoro():
    if not os.path.isdir(os.path.join(LAVORO, '.git')):
        os.makedirs(CASA, exist_ok=True)
        esegui(['gh', 'repo', 'clone', REPO, LAVORO])
    esegui(['git', '-c', 'credential.helper=', '-c', 'credential.helper=!gh auth git-credential',
            'pull', '-q', '--ff-only'], cwd=LAVORO)
    ga = os.path.join(LAVORO, '.gitattributes')
    if not os.path.exists(ga) or '* -text' not in open(ga).read():
        open(ga, 'w', newline='\n').write('# la firma copre i byte esatti: niente conversioni degli a capo\n* -text\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[1])
    ap.add_argument('--varianti', default='hub-pannello')
    ap.add_argument('--nodi', default='', help='schede dei nodi da pubblicare, o "tutti"')
    ap.add_argument('--prova', action='store_true', help='compila, controlla e firma, ma non pubblica')
    ap.add_argument('--note', default='', help='testo della release')
    ap.add_argument('--guasto', action='store_true',
                    help='firmware che riparte prima di confermarsi: SOLO per provare il rollback')
    a = ap.parse_args()

    varianti = [v.strip() for v in a.varianti.split(',') if v.strip()]
    for v in varianti:
        if v not in VARIANTI:
            sys.exit('variante sconosciuta: %s (note: %s)' % (v, ', '.join(VARIANTI)))
    nodi = list(NODI) if a.nodi.strip() == 'tutti' else [v.strip() for v in a.nodi.split(',') if v.strip()]
    for v in nodi:
        if v not in NODI:
            sys.exit('scheda di nodo sconosciuta: %s (note: %s)' % (v, ', '.join(NODI)))
    if not varianti and not nodi:
        sys.exit('niente da pubblicare')
    versione, numero = versione_firmware()
    vnodo, nnodo = versione_firmware(SKETCH_NODO, 'MeteoNode_C3.ino')
    extra = ['-DPROVA_ROLLBACK=1'] if a.guasto else []
    def ver(v):
        return (vnodo, nnodo) if v in NODI else (versione, numero)
    def tag(v):
        return ('nodo-' + vnodo) if v in NODI else versione
    tutte = varianti + nodi
    print('hub %s (%d), nodi %s (%d)%s, varianti: %s' % (versione, numero, vnodo, nnodo,
          ' GUASTE APPOSTA' if a.guasto else '', ', '.join(tutte)))
    if nodi and pem_di(SKETCH_NODO) != pem_di(SKETCH):
        sys.exit('la chiave pubblica di MeteoNode_C3/aggiorna_chiave.h NON e\' quella dell\'hub')

    if not os.path.exists(CHIAVE):
        sys.exit('chiave privata non trovata in ' + CHIAVE)
    privata = serialization.load_pem_private_key(open(CHIAVE, 'rb').read(), None)
    pubblica = chiave_pubblica_firmware()
    if privata.public_key().public_numbers() != pubblica.public_numbers():
        sys.exit('la chiave privata NON corrisponde a quella in aggiorna_chiave.h: gli hub rifiuterebbero tutto')

    if not a.prova:
        prepara_lavoro()
        manifest = json.load(open(os.path.join(LAVORO, 'manifest.json'), encoding='utf-8'))
    else:
        manifest = {'formato': 1, 'varianti': {}}
        try:
            manifest = json.loads(urllib.request.urlopen(PAGES + 'manifest.json', timeout=15).read())
        except Exception as e:
            print('  (manifest pubblicato non leggibile: %s)' % e)
    for v in tutte:
        prec = manifest.get('varianti', {}).get(v)
        if prec and prec['numero'] >= ver(v)[1]:
            sys.exit('%s: pubblicata gia\' la %s, e %s non e\' piu\' alta. Alza FW_VERSION.'
                     % (v, prec['versione'], ver(v)[0]))

    tmp = tempfile.mkdtemp(prefix='pubblica-')
    try:
        for sk, dest in ((SKETCH, SORGENTI), (SKETCH_NODO, SORGENTI_NODO)):
            if os.path.isdir(dest):
                shutil.rmtree(dest)
            shutil.copytree(sk, dest, ignore=shutil.ignore_patterns('secrets.h', 'build', 'tools', 'www', 'cad', '.git*'))
            assert not os.path.exists(os.path.join(dest, 'secrets.h'))
        vietati = segreti()
        binari = {}
        for v in tutte:
            b = compila(v, extra)
            dati = open(b, 'rb').read()
            for nome, val in vietati:
                if val in dati:
                    sys.exit('FERMO: %s di secrets.h e\' dentro il .bin di %s' % (nome, v))
            if ver(v)[0].encode() not in dati:
                sys.exit('il .bin di %s non contiene "%s": compilato il sorgente giusto?' % (v, ver(v)[0]))
            nome = '%s-%s.bin' % (v, ver(v)[0])
            dest = os.path.join(tmp, nome)
            shutil.copyfile(b, dest)
            binari[v] = dest
            print('  %s: %d byte, sha256 %s..., nessun segreto (%d controllati)'
                  % (nome, len(dati), hashlib.sha256(dati).hexdigest()[:12], len(vietati)))

        oggi = datetime.datetime.now().strftime('%Y-%m-%d %H:%M')
        manifest.setdefault('formato', 1)
        manifest.setdefault('varianti', {})
        for v, p in binari.items():
            dati = open(p, 'rb').read()
            voce = {
                'versione': ver(v)[0],
                'numero': ver(v)[1],
                'url': 'https://github.com/%s/releases/download/%s/%s' % (REPO, tag(v), os.path.basename(p)),
                'byte': len(dati),
                'sha256': hashlib.sha256(dati).hexdigest(),
                'data': oggi,
            }
            if a.guasto:
                voce['prova_rollback'] = True
            manifest['varianti'][v] = voce
        corpo = (json.dumps(manifest, indent=2, ensure_ascii=False) + '\n').encode('utf-8')
        firma = privata.sign(corpo, ec.ECDSA(hashes.SHA256()))
        pubblica.verify(firma, corpo, ec.ECDSA(hashes.SHA256()))   # alza un'eccezione se non torna
        firma_b64 = base64.b64encode(firma).decode() + '\n'
        print('  manifest firmato e verificato con la chiave del firmware')

        if a.prova:
            out = os.path.join(CASA, 'prova-pubblicazione')
            if os.path.isdir(out):
                shutil.rmtree(out)
            os.makedirs(out)
            open(os.path.join(out, 'manifest.json'), 'wb').write(corpo)
            open(os.path.join(out, 'manifest.sig'), 'w', newline='\n').write(firma_b64)
            for p in binari.values():
                shutil.copy(p, out)
            print('PROVA: niente pubblicato. Risultato in', out)
            return

        # 4. prima i file...
        gruppi = {}
        for v, p in binari.items():
            gruppi.setdefault(tag(v), []).append(p)
        for t, file in gruppi.items():
            note = a.note or ('Firmware %s per %s.%s' % (t, ', '.join(os.path.basename(p) for p in file),
                              ' GUASTO APPOSTA per provare il rollback: non installare.' if a.guasto else ''))
            esiste = subprocess.run(['gh', 'release', 'view', t, '--repo', REPO],
                                    capture_output=True).returncode == 0
            if esiste:
                esegui(['gh', 'release', 'upload', t, '--clobber', '--repo', REPO] + file)
            else:
                esegui(['gh', 'release', 'create', t, '--repo', REPO, '--title', t, '--notes', note] + file)
            print('  release %s: %s' % (t, ', '.join(os.path.basename(p) for p in file)))

        # 5. ...poi il manifest che li nomina.
        open(os.path.join(LAVORO, 'manifest.json'), 'wb').write(corpo)
        open(os.path.join(LAVORO, 'manifest.sig'), 'w', newline='\n').write(firma_b64)
        esegui(['git', 'add', 'manifest.json', 'manifest.sig', '.gitattributes'], cwd=LAVORO)
        esegui(['git', 'commit', '-q', '-m', 'manifest: %s%s' % (', '.join('%s %s' % (v, ver(v)[0]) for v in tutte),
                ' (GUASTO, prova di rollback)' if a.guasto else '')], cwd=LAVORO)
        # Le credenziali le da' gh, solo per questo comando: il git del PC non
        # ne ha per HTTPS, e la configurazione globale non si tocca.
        esegui(['git', '-c', 'credential.helper=', '-c', 'credential.helper=!gh auth git-credential',
                'push', '-q'], cwd=LAVORO)
        print('  manifest pubblicato')

        # 6. Pages ci mette un po' (e tiene una cache di qualche minuto).
        for _ in range(30):
            try:
                m = urllib.request.urlopen(PAGES + 'manifest.json?t=%d' % time.time(), timeout=15).read()
                s = urllib.request.urlopen(PAGES + 'manifest.sig?t=%d' % time.time(), timeout=15).read()
                if m == corpo:
                    pubblica.verify(base64.b64decode(s), m, ec.ECDSA(hashes.SHA256()))
                    print('FATTO: Pages serve il manifest nuovo, firma verificata.')
                    return
            except Exception:
                pass
            time.sleep(10)
        print('ATTENZIONE: Pages non serve ancora il manifest nuovo dopo 5 minuti (cache?): ricontrollare.')
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    main()
