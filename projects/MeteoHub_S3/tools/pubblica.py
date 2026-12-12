#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Compila, firma e pubblica il firmware dell'hub per l'aggiornamento automatico
(aggiorna.h, voce 47 del backlog).

    python tools/pubblica.py --prova                 # tutto tranne la pubblicazione
    python tools/pubblica.py                         # variante hub-pannello
    python tools/pubblica.py --varianti hub-pannello,hub-senza
    python tools/pubblica.py --guasto                # SOLO per provare il rollback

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


def versione_firmware():
    ino = open(os.path.join(SKETCH, 'MeteoHub_S3.ino'), encoding='utf-8').read()
    m = re.search(r'FW_VERSION\[\]\s*=\s*"(v(\d+))"', ino)
    if not m:
        sys.exit('FW_VERSION non trovata nel .ino')
    return m.group(1), int(m.group(2))


def segreti():
    """I valori di secrets.h che non devono MAI finire in un .bin pubblico."""
    p = os.path.join(SKETCH, 'secrets.h')
    if not os.path.exists(p):
        return []
    s = open(p, encoding='utf-8').read()
    out = []
    for nome, minimo in (('WIFI_SSID', 3), ('WIFI_PASSWORD', 4), ('OTA_PASSWORD', 8), ('WEB_PASS', 8)):
        m = re.search(r'#define\s+%s\s+"([^"]*)"' % nome, s)
        if m and len(m.group(1)) >= minimo:
            out.append((nome, m.group(1).encode()))
    return out


def chiave_pubblica_firmware():
    h = open(os.path.join(SKETCH, 'aggiorna_chiave.h'), encoding='utf-8').read()
    righe = re.findall(r'"([^"]*)\\n"', h)
    return serialization.load_pem_public_key(('\n'.join(righe) + '\n').encode())


def compila(variante, extra):
    src = SORGENTI
    # Una cartella per variante E per insieme di flag: cambiare i flag nella
    # stessa cartella lascerebbe oggetti compilati con quelli vecchi.
    build = os.path.join(BUILD, variante + ('-guasto' if extra else ''))
    flag = ' '.join(VARIANTI[variante] + extra)
    cmd = [CLI, 'compile', '--fqbn', FQBN, '--libraries', os.path.join(RADICE, 'libraries'),
           '--build-path', build]
    if flag:
        cmd += ['--build-property', 'compiler.cpp.extra_flags=' + flag]
    cmd.append(src)
    print('  compilo %s %s' % (variante, flag))
    esegui(cmd, cattura=True)
    return os.path.join(build, 'MeteoHub_S3.ino.bin')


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
    ap.add_argument('--prova', action='store_true', help='compila, controlla e firma, ma non pubblica')
    ap.add_argument('--note', default='', help='testo della release')
    ap.add_argument('--guasto', action='store_true',
                    help='firmware che riparte prima di confermarsi: SOLO per provare il rollback')
    a = ap.parse_args()

    varianti = [v.strip() for v in a.varianti.split(',') if v.strip()]
    for v in varianti:
        if v not in VARIANTI:
            sys.exit('variante sconosciuta: %s (note: %s)' % (v, ', '.join(VARIANTI)))
    versione, numero = versione_firmware()
    extra = ['-DPROVA_ROLLBACK=1'] if a.guasto else []
    print('versione %s (%d)%s, varianti: %s' % (versione, numero, ' GUASTA APPOSTA' if a.guasto else '',
                                                ', '.join(varianti)))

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
    for v in varianti:
        prec = manifest.get('varianti', {}).get(v)
        if prec and prec['numero'] >= numero:
            sys.exit('%s: pubblicata gia\' la %s, e %s non e\' piu\' alta. Alza FW_VERSION.'
                     % (v, prec['versione'], versione))

    tmp = tempfile.mkdtemp(prefix='pubblica-')
    try:
        if os.path.isdir(SORGENTI):
            shutil.rmtree(SORGENTI)
        shutil.copytree(SKETCH, SORGENTI, ignore=shutil.ignore_patterns('secrets.h', 'build', 'tools', 'www', '.git*'))
        assert not os.path.exists(os.path.join(SORGENTI, 'secrets.h'))
        vietati = segreti()
        binari = {}
        for v in varianti:
            b = compila(v, extra)
            dati = open(b, 'rb').read()
            for nome, val in vietati:
                if val in dati:
                    sys.exit('FERMO: %s di secrets.h e\' dentro il .bin di %s' % (nome, v))
            if versione.encode() not in dati:
                sys.exit('il .bin di %s non contiene "%s": compilato il sorgente giusto?' % (v, versione))
            nome = '%s-%s.bin' % (v, versione)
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
                'versione': versione,
                'numero': numero,
                'url': 'https://github.com/%s/releases/download/%s/%s' % (REPO, versione, os.path.basename(p)),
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
        note = a.note or ('Firmware %s per %s.%s' % (versione, ', '.join(varianti),
                          ' GUASTO APPOSTA per provare il rollback: non installare.' if a.guasto else ''))
        esiste = subprocess.run(['gh', 'release', 'view', versione, '--repo', REPO],
                                capture_output=True).returncode == 0
        if esiste:
            esegui(['gh', 'release', 'upload', versione, '--clobber', '--repo', REPO] + list(binari.values()))
        else:
            esegui(['gh', 'release', 'create', versione, '--repo', REPO, '--title', versione,
                    '--notes', note] + list(binari.values()))
        print('  release %s: %s' % (versione, ', '.join(os.path.basename(p) for p in binari.values())))

        # 5. ...poi il manifest che li nomina.
        open(os.path.join(LAVORO, 'manifest.json'), 'wb').write(corpo)
        open(os.path.join(LAVORO, 'manifest.sig'), 'w', newline='\n').write(firma_b64)
        esegui(['git', 'add', 'manifest.json', 'manifest.sig', '.gitattributes'], cwd=LAVORO)
        esegui(['git', 'commit', '-q', '-m', 'manifest: %s per %s%s' % (versione, ', '.join(varianti),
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
