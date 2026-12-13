# Install / Instalar

[English](#english) · [Português](#português)

> **Only DJI Goggles 3 on firmware 01.00.1600 (build 38460).** On any other device or firmware the scripts exit
> and do nothing. Receive only. It writes only to `/cache/upgrade_test` and `/data/local/tmp`. Use at your own
> risk. Not affiliated with DJI.

---

## English

This guide installs **v0.2 (stable)** from the release zip. It takes about 10 minutes, one time.

### You need

- DJI Goggles 3 on firmware **01.00.1600**.
- A USB-C cable and a Mac or Linux computer (tested on macOS).
- `adb` (Android platform-tools). macOS: `brew install android-platform-tools`.
- Python 3.
- The release zip `goggles3-analog-v0.2.0.zip` from
  [Releases](https://github.com/pdrohm/goggles3-analog-sdr/releases/latest), unzipped.

### 1. Turn on root ADB

Power the goggles on and connect them to the computer by USB. Then:

```sh
git clone https://github.com/pdrohm/goggles3-analog-sdr.git
cd goggles3-analog-sdr
python3 -m venv .venv
.venv/bin/pip install pyusb libusb-package
.venv/bin/python -I goggles3-backup/scripts/duml_adb_enable.py --enable --i-approve --out /tmp/g3_adb
adb devices
```

The script prints `USB torn down ... (expected)`, then `adb devices` lists the goggles.
Root ADB lasts **until the next power-off**. Repeat this step any time you need adb again.

### 2. Copy the files

In the unzipped `goggles3-analog-v0.2.0` folder:

```sh
adb shell mkdir -p /data/local/tmp/odji/ui/mods /data/local/tmp/odji/autostart /cache/upgrade_test
adb push s2_sdr_fpvd s2_usb3_ctl die_probe /data/local/tmp/
adb push s2_ap_hook_g3.bin /data/local/tmp/s2_ap_hook.bin
adb push libodji_loader.so /data/local/tmp/odji/ui/
adb push mod_display_hook.so mod_input_guard.so mod_menu_inject.so mod_sdr_view.so /data/local/tmp/odji/ui/mods/
adb push bringup_on.sh watchdog.sh /data/local/tmp/odji/autostart/
adb push persist.sh /cache/upgrade_test/persist.sh
adb shell chmod 755 /data/local/tmp/s2_sdr_fpvd /data/local/tmp/s2_usb3_ctl /data/local/tmp/die_probe /cache/upgrade_test/persist.sh
```

Do **not** copy `mod_analog_menu.so` into `mods/`. It is an older menu, and the loader loads every file in that
folder.

### 3. Turn on the autostart

```sh
adb shell 'C=/cache/upgrade_test; CMD="/system/bin/sh $C/persist.sh # upgrade_test"; printf "%s" "$CMD" > $C/UP_INFO_BLK_UP_TEST_SAVED_CMD; printf "upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n" ${#CMD} > $C/upgrade_info; sync'
```

At each power-on the stock `upgrade_test` tool runs this saved command, and `persist.sh` saves it again for the
next boot (idea from [OpenGoggles](https://github.com/morrob955/OpenGoggles)).

### 4. Restart the goggles

Power the goggles off and on. After about a minute, **Analog** is the last item of the side menu, and the video
starts on 5800 MHz (F4). Pick your band and channel in **Analog**, or use **Scan channels**.

### Turn it off or remove it

You need root ADB again (step 1) for these.

- Pause the autostart and keep the files: `adb shell touch /data/local/tmp/odji/autostart-off`
- Remove everything:

  ```sh
  adb shell rm -f /cache/upgrade_test/persist.sh /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD
  adb shell ': > /cache/upgrade_test/upgrade_info'
  adb shell rm -rf /data/local/tmp/odji /data/local/tmp/s2_sdr_fpvd /data/local/tmp/s2_usb3_ctl /data/local/tmp/die_probe /data/local/tmp/s2_ap_hook.bin
  ```

  Then power the goggles off and on.

A DJI firmware update or a factory reset also removes everything.

### If something goes wrong

- **`adb devices` is empty:** root ADB ends at power-off. Do step 1 again.
- **No Analog in the menu:** do step 1, then read the log:
  `adb shell cat /data/local/tmp/odji/autostart.log`
- **"SEM SINAL" (no signal) on screen:** check the channel of your VTX, or run **Scan channels**.
- **The video stops after a long time:** the watchdog restarts the radio in about a minute.

### Beta versions (v0.3, v0.4)

There is no zip for them yet. The files are in `versions/2026-12-12_v0.4_mode_switch/` (notes in `NOTES.md`, in
Portuguese) and `build/`. They are for testers who already run v0.2. See [CHANGELOG.md](CHANGELOG.md).

---

## Português

Este guia instala a **v0.2 (estável)** pelo zip da versão. Leva uns 10 minutos, uma vez só.

### Você precisa de

- DJI Goggles 3 com firmware **01.00.1600**.
- Um cabo USB-C e um computador Mac ou Linux (testado no macOS).
- `adb` (Android platform-tools). No macOS: `brew install android-platform-tools`.
- Python 3.
- O zip `goggles3-analog-v0.2.0.zip` de
  [Releases](https://github.com/pdrohm/goggles3-analog-sdr/releases/latest), descompactado.

### 1. Ligar o ADB root

Ligue o óculos e conecte no computador pelo USB. Depois:

```sh
git clone https://github.com/pdrohm/goggles3-analog-sdr.git
cd goggles3-analog-sdr
python3 -m venv .venv
.venv/bin/pip install pyusb libusb-package
.venv/bin/python -I goggles3-backup/scripts/duml_adb_enable.py --enable --i-approve --out /tmp/g3_adb
adb devices
```

O script mostra `USB torn down ... (expected)` e depois o `adb devices` lista o óculos.
O ADB root dura **até desligar o óculos**. Repita este passo sempre que precisar do adb de novo.

### 2. Copiar os arquivos

Dentro da pasta descompactada `goggles3-analog-v0.2.0`, rode os comandos do
[passo 2 em inglês](#2-copy-the-files) (são os mesmos).

**Não** copie o `mod_analog_menu.so` para `mods/`. É um menu antigo, e o carregador abre todo arquivo dessa pasta.

### 3. Ligar a partida automática

Rode o comando do [passo 3 em inglês](#3-turn-on-the-autostart). A cada partida, o programa original
`upgrade_test` roda o comando salvo, e o `persist.sh` salva de novo para a próxima vez (ideia do
[OpenGoggles](https://github.com/morrob955/OpenGoggles)).

### 4. Reiniciar o óculos

Desligue e ligue o óculos. Em cerca de um minuto, **Analog** aparece no fim do menu lateral, e o vídeo começa em
5800 MHz (F4). Escolha banda e canal em **Analog**, ou use **Buscar canais**.

### Desligar ou remover

Para isso você precisa do ADB root de novo (passo 1).

- Pausar a partida e manter os arquivos: `adb shell touch /data/local/tmp/odji/autostart-off`
- Remover tudo: rode os comandos de [remoção em inglês](#turn-it-off-or-remove-it) e depois desligue e ligue o
  óculos.

Uma atualização da DJI ou um reset de fábrica também apaga tudo.

### Se algo der errado

- **`adb devices` vazio:** o ADB root acaba ao desligar. Faça o passo 1 de novo.
- **Analog não aparece no menu:** faça o passo 1 e leia o log:
  `adb shell cat /data/local/tmp/odji/autostart.log`
- **"SEM SINAL" na tela:** confira o canal do seu VTX, ou use **Buscar canais**.
- **O vídeo para depois de muito tempo:** o vigia liga o rádio de novo em cerca de um minuto.

### Versões beta (v0.3, v0.4)

Ainda não têm zip. Os arquivos estão em `versions/2026-12-12_v0.4_mode_switch/` (notas no `NOTES.md`) e em
`build/`. São para quem já usa a v0.2 e quer testar. Veja o [CHANGELOG.md](CHANGELOG.md).
