# Install / Instalar

[English](#english) · [Português](#português)

> **Only DJI Goggles 3 on firmware 01.00.1600 (build 38460).** On any other device or firmware the scripts stop
> and do nothing. Receive only. It writes only to `/cache/upgrade_test` and `/data/local/tmp`. Use at your own
> risk. Not affiliated with DJI.

---

## English

### You need

- DJI Goggles 3 on firmware **01.00.1600**.
- A USB-C **data** cable and a Mac or Linux computer (tested on macOS). Windows: see below.
- [uv](https://docs.astral.sh/uv/getting-started/installation/) or [Python 3](https://www.python.org/downloads/).
  The installer gets `adb` by itself.

### Install (the easy way)

1. Download the latest `goggles3-analog-v*.zip` from
   [Releases](https://github.com/pdrohm/goggles3-analog-sdr/releases/latest) and unzip it.
2. Turn the goggles on and connect them to the computer by USB. Wait for the normal screen.
3. **Mac:** double-click `Install.command`. The first time, macOS may say it cannot check the developer: open
   **System Settings > Privacy & Security**, click **Open Anyway**, then double-click `Install.command` again.
   **Linux:** open a terminal in the unzipped folder and run `./install-easy.sh`.
4. Wait for **DONE**, then power the goggles off and on.

What it does: it finds `adb`, or downloads Google's platform-tools into `platform-tools/` in the same folder. If
the goggles are not in `adb`, it turns on root ADB over USB (until the next power-off) with
`tools/duml_adb_enable.py` (through `uv`, or a local Python venv in `python-venv/`). Then it runs `./install.sh`,
which checks the firmware, copies the files, checks every copy and turns on the autostart. It also updates an
older version in place. On Linux, the first time, it can ask to add a udev rule (with `sudo`) so that your user
can open the goggles' USB.

**Language of the menus:** the tinkerglass menus follow the goggles' own language (Settings > About):
Portuguese when the goggles are in Portuguese, English for any other language. To fix one:
`./install-easy.sh --lang pt` (or `--lang en`, or `--lang auto` to follow the goggles again; `./install.sh` takes
the same option). An install without `--lang` keeps the choice that is already on the goggles.

**Windows:** not supported yet. Turning on ADB needs the libusb/WinUSB driver on the goggles' USB interface 4
(installed by hand with Zadig), and `install.sh` needs a bash shell. This is not tested. Use a Mac or Linux.

### Install by hand (with your own adb and Python)

With `adb` (macOS: `brew install android-platform-tools`) and Python 3 installed, open a terminal in the
unzipped folder and run `./install.sh` (option: `--lang auto|en|pt`).

### Analog or digital

v0.5:

- **Select Aircraft > ANALOG** (the last row): analog comes on, no restart. The first time it searches the band
  and lists the active channels: pick yours.
- Joystick up over the analog picture: the quick bar (band, channel, signal).
- **Select Aircraft >** your O4 aircraft: back to digital, no restart.
- Analog is refused while an O4 aircraft is armed.
- At power-on the goggles always start in digital. Settings: **More > tinkerglass**.

v0.4:

- **Analog video** in the Analog menu: analog comes on in about 15 seconds, no restart.
- **Back to digital (restarts)** > **Yes**: the goggles restart in digital mode.
- At power-on the goggles always start in digital, with the Analog menu ready.

### Remove

In the same folder: `./uninstall.sh`, then power the goggles off and on. A DJI firmware update or a factory
reset also removes everything.

To pause the autostart and keep the files: `adb shell touch /data/local/tmp/odji/autostart-off`
(needs root ADB: run `./install.sh` again to undo, or see the manual steps).

### If something goes wrong

- **"could not turn on ADB":** close DJI Assistant if it is open, unplug, plug again, wait for the normal screen
  and run the installer again. The details are in `$TMPDIR/g3a-easy.log` (Mac) or `/tmp/g3a-easy.log` (Linux).
- **No ANALOG in Select Aircraft after the restart:** run these (with root ADB on) and look at the last lines:
  `adb shell cat /data/local/tmp/odji/autostart.log` and `adb shell tail -50 /data/local/tmp/odji/tg/log/tinkerglass.log`
- **"SEM SINAL" (no signal) on screen:** check the channel of your VTX, or run **Scan channels**.
- **The video stops after a long time:** the watchdog starts the radio again in about a minute.

### Manual install (what `install.sh` does)

Root ADB: in the unzipped folder,

```sh
python3 -m venv /tmp/g3a-venv && /tmp/g3a-venv/bin/pip install pyusb libusb-package
/tmp/g3a-venv/bin/python -I tools/duml_adb_enable.py --enable --i-approve --out /tmp/g3a_adb
adb devices
```

Then copy the version folder, check it, link it and turn on the autostart (v0.5):

```sh
T=/data/local/tmp; D=$T/odji; V=$D/tg/vendor; S=$T/g3a-stage; DIR=$(cat tg/dir)
adb shell "mkdir -p $S $V $D/tg/data/analog /cache/upgrade_test"
adb push "tg/$DIR" tg/files persist.sh $S/
adb shell "cd $S/$DIR && while read -r m sum p; do [ \"\$(sha256sum \$p | cut -d' ' -f1)\" = \$sum ] || echo BAD \$p; \
  chmod \$m \$p; done < $S/files"          # prints nothing when every file is good
adb shell "set -e; mv $S/$DIR $V/$DIR; cp $S/files $V/$DIR/.files; ln -sfn $DIR $V/current; \
  cp -f $S/persist.sh /cache/upgrade_test/persist.sh; chmod 755 /cache/upgrade_test/persist.sh; rm -rf $S; sync"
adb shell 'C=/cache/upgrade_test; CMD="/system/bin/sh $C/persist.sh # upgrade_test"; printf "%s" "$CMD" > $C/UP_INFO_BLK_UP_TEST_SAVED_CMD; printf "upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n" ${#CMD} > $C/upgrade_info; sync'
```

Language of the menus (`en` or `pt`, no newline): `adb shell "printf pt > $D/tg/config/lang"`.

Files are renamed into place (not written over) because, on an update, the running UI has the mods loaded.
At each power-on the stock `upgrade_test` tool runs the saved command, and `persist.sh` saves it again for the
next boot (idea from [OpenGoggles](https://github.com/morrob955/OpenGoggles)).

---

## Português

### Você precisa de

- DJI Goggles 3 com firmware **01.00.1600**.
- Um cabo USB-C **de dados** e um computador Mac ou Linux (testado no macOS). Windows: veja abaixo.
- [uv](https://docs.astral.sh/uv/getting-started/installation/) ou [Python 3](https://www.python.org/downloads/).
  O instalador pega o `adb` sozinho.

### Instalar (do jeito fácil)

1. Baixe o `goggles3-analog-v*.zip` mais novo em
   [Releases](https://github.com/pdrohm/goggles3-analog-sdr/releases/latest) e descompacte.
2. Ligue o óculos e conecte no computador pelo USB. Espere a tela normal.
3. **Mac:** clique duas vezes em `Install.command`. Na primeira vez o macOS pode dizer que não consegue verificar
   o desenvolvedor: abra **Ajustes do Sistema > Privacidade e Segurança**, clique em **Abrir Mesmo Assim** e clique
   duas vezes em `Install.command` de novo.
   **Linux:** abra um terminal na pasta descompactada e rode `./install-easy.sh`.
4. Espere o **PRONTO** e depois desligue e ligue o óculos.

O que ele faz: acha o `adb`, ou baixa o platform-tools do Google para `platform-tools/` na mesma pasta. Se o óculos
não aparece no `adb`, ele liga o ADB root pelo USB (até desligar o óculos) com o `tools/duml_adb_enable.py` (pelo
`uv`, ou por um venv local do Python em `python-venv/`). Depois roda o `./install.sh`, que confere o firmware, copia
os arquivos, confere cada cópia e liga a partida automática. Ele também atualiza uma versão antiga. No Linux, na
primeira vez, ele pode pedir para adicionar uma regra do udev (com `sudo`) para o seu usuário abrir o USB do óculos.

**Idioma dos menus:** os menus do tinkerglass seguem o idioma do próprio óculos (Configurações > Sobre):
português quando o óculos está em português, inglês para qualquer outro idioma. Para fixar um:
`./install-easy.sh --lang pt` (ou `--lang en`, ou `--lang auto` para voltar a seguir o óculos; o `./install.sh`
aceita a mesma opção). Uma instalação sem `--lang` mantém a escolha que já está no óculos.

**Windows:** ainda não funciona. Ligar o ADB precisa do driver libusb/WinUSB na interface USB 4 do óculos
(instalado na mão com o Zadig), e o `install.sh` precisa de um shell bash. Isso não foi testado. Use Mac ou Linux.

### Instalar na mão (com seu adb e Python)

Com o `adb` (no macOS: `brew install android-platform-tools`) e o Python 3 instalados, abra um terminal na pasta
descompactada e rode `./install.sh` (opção: `--lang auto|en|pt`).

### Analógico ou digital

v0.5:

- **Select Aircraft > ANALOG** (a última linha): o analógico liga, sem reiniciar. Na primeira vez ele busca a banda
  e lista os canais ativos: escolha o seu.
- Joystick para cima sobre a imagem analógica: a barra rápida (banda, canal, sinal).
- **Select Aircraft >** seu drone O4: volta ao digital, sem reiniciar.
- O analógico é recusado com um drone O4 armado.
- Ao ligar, o óculos sempre começa no digital. Ajustes: **More > tinkerglass**.

v0.4:

- **Vídeo analógico** no menu Analog: o analógico liga em uns 15 segundos, sem reiniciar.
- **Voltar ao digital (reinicia)** > **Sim**: o óculos reinicia no digital.
- Ao ligar, o óculos sempre começa no digital, com o menu Analog pronto.

### Remover

Na mesma pasta: `./uninstall.sh`, depois desligue e ligue o óculos. Uma atualização da DJI ou um reset de
fábrica também apaga tudo.

Para pausar a partida e manter os arquivos: `adb shell touch /data/local/tmp/odji/autostart-off`
(precisa do ADB root: rode o `./install.sh` de novo para desfazer).

### Se algo der errado

- **"não deu para ligar o ADB" / "could not turn on ADB":** feche o DJI Assistant se estiver aberto, desconecte,
  conecte de novo, espere a tela normal e rode o instalador de novo. Os detalhes ficam em `$TMPDIR/g3a-easy.log` (Mac)
  ou `/tmp/g3a-easy.log` (Linux).
- **ANALOG não aparece em Select Aircraft depois de reiniciar:** rode isto (com o ADB root ligado) e veja as últimas
  linhas: `adb shell cat /data/local/tmp/odji/autostart.log` e `adb shell tail -50 /data/local/tmp/odji/tg/log/tinkerglass.log`
- **"SEM SINAL" na tela:** confira o canal do seu VTX, ou use **Buscar canais**.
- **O vídeo para depois de muito tempo:** o vigia liga o rádio de novo em cerca de um minuto.

### Instalação manual

Os comandos estão na [parte em inglês](#manual-install-what-installsh-does) (são os mesmos).
