#!/system/bin/sh
# Goggles 3 analógico: partida automática (fw 01.00.1600, build 38460).
# Ideia do OpenGoggles (morrob955, MIT): o binário stock `upgrade_test load_cmd`
# roda a cada partida (product_debug_config -> start_upgrade_test.sh -r) e
# executa o comando salvo em /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD.
# Comando armado: /system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test
#
# Grava só em /cache/upgrade_test e /data/local/tmp. Nada em /system, /vendor,
# partida ou firmware do rádio (o gancho do rádio fica só na RAM).
#
# Desligar sem o Mac não dá; com o Mac:
#   touch /data/local/tmp/odji/autostart-off   -> só re-arma, não liga nada
#   rm /cache/upgrade_test/persist.sh /cache/upgrade_test/UP_INFO_BLK_UP_TEST_SAVED_CMD
#      e esvaziar /cache/upgrade_test/upgrade_info -> volta 100 % ao stock

D=/data/local/tmp/odji
T=/data/local/tmp
C=/cache/upgrade_test
LOG=$D/autostart.log
BOOT=$(getprop persist.sys.boot_index)
log() { echo "[$(date +%H:%M:%S)] boot $BOOT: $*" >> "$LOG"; sync; }

# 0) Só no nosso óculos e no nosso firmware.
[ "$(getprop ro.product.device)" = "e3t_zv902" ] || exit 0
[ "$(getprop ro.build.version.incremental)" = "38460" ] || exit 0

# 1) SELinux permissive (só na RAM, até desligar). Com guarda: só mexe se o
#    valor for exatamente o esperado deste kernel.
V=$(busybox devmem 0x17B6648 32)
if [ "$V" = "0x01000100" ]; then busybox devmem 0x17B6649 8 0x00; fi
log "persist.sh rodou; selinux=$(getenforce) bootmode=$(getprop ro.bootmode)"

# 2) Re-armar depois que o upgrade_test apagar o bloco (ele apaga após system()).
#    v0.3: tenta cedo e muitas vezes (1 s .. 60 s).  Em modo carregador (óculos desligado no cabo USB) o sistema
#    pode parar logo; antes, o único re-arme em 8 s às vezes não acontecia e o boot normal seguinte ficava stock.
#    v0.4: setsid (sessão própria: não morre junto com o upgrade_test) e checagem a cada 0,5 s nos primeiros 10 s.
export BOOT LOG
setsid sh -c '
  C=/cache/upgrade_test
  CMD="/system/bin/sh /cache/upgrade_test/persist.sh # upgrade_test"
  LEN=$(printf "%s" "$CMD" | busybox wc -c)
  n=0; ok=0
  while [ $n -lt 70 ]; do
    if [ $n -lt 20 ]; then sleep 0.5; else sleep 2; fi
    n=$((n+1))
    if [ ! -s $C/UP_INFO_BLK_UP_TEST_SAVED_CMD ]; then
      printf "%s" "$CMD" > $C/UP_INFO_BLK_UP_TEST_SAVED_CMD
      printf "upgrade_tag:client_saved_cmd_size\nvalue:0x%x\n" "$LEN" > $C/upgrade_info
      sync; ok=$((ok+1))
      [ $ok -eq 1 ] && { echo "[$(date +%H:%M:%S)] boot $BOOT: re-armado em ${n}a checagem" >> "$LOG"; sync; }
    fi
  done
  echo "[$(date +%H:%M:%S)] boot $BOOT: re-armado ($ok vezes)" >> "$LOG"; sync
' </dev/null >/dev/null 2>&1 &

# Chave para desligar a partida (sem apagar nada).
if [ -f $D/autostart-off ]; then log "autostart-off: nada ligado"; exit 0; fi

# 3) Tela com os mods (v0.5: tinkerglass; v0.4: menu Analog).
(
  # Esperar a tela stock subir.
  i=0; while ! pidof dji_glasses >/dev/null && [ $i -lt 90 ]; do sleep 1; i=$((i+1)); done
  # v0.3: sem tela = modo carregador (óculos desligado no cabo USB): não ligar nada.
  if ! pidof dji_glasses >/dev/null || [ "$(getprop ro.bootmode)" = "charger" ]; then
    log "sem tela (modo carregador?): nada ligado"
    exit 0
  fi
  sleep 15

  # v0.5: a plataforma do tinkerglass (tgd + loader + mods), instalada em $D/tg (nunca em /vendor).
  #   O tgd para a tela stock, sobe a tela com os mods e volta à stock se ela falhar. Sempre no digital:
  #   o ANALOG da lista Select Aircraft (ou a barra rápida) liga o analógico; escolher um drone O4 volta ao digital.
  TGD=$D/tg/vendor/current/bin/tgd
  if [ -x $TGD ]; then
    : > $D/tg/data/analog/analog.cmd 2>/dev/null   # nenhum pedido velho de analógico na partida
    # O domínio da tela stock (dji_services) entra no exec do /system/bin/sh: /data é nosuid, e o kernel recusa
    # trocar de domínio no exec de um arquivo dali (mesmo em permissive). O sh então roda o tgd sem trocar.
    runcon u:r:dji_services:s0 /system/bin/sh -c "ulimit -c 0; exec $TGD start --detach" >> $LOG 2>&1
    log "tinkerglass: tgd start rc=$?"
    exit 0
  fi

  # v0.4 (sem a v0.5 instalada): a partida é sempre no digital, com o menu Analog pronto.
  #   Analog > Vídeo analógico liga o analógico (~15 s, sem reiniciar); Voltar ao digital reinicia.
  MODO=digital
  echo digital > $D/modo
  rm -f $D/bg.conf   # digital: as fotos normais da DJI (o modo.sh põe o fundo preto ao ligar o analógico)

  # 3a) Tela com mods. Volta à tela stock se morrer em 10 s.
  if [ -f $D/ui/libodji_loader.so ] && [ -f $D/ui/mods/mod_menu_inject.so ]; then
    rm -f $D/sdr-view-off $D/analog-on $D/overlay-on $D/video-stop $D/ui-shot-on
    [ "$MODO" = digital ] && touch $D/video-stop $D/sdr-view-off   # digital: sem o vídeo analógico na tela
    setprop dji.glasses_service 0
    kill $(pidof dji_glasses) 2>/dev/null
    i=0; while pidof dji_glasses >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
    pidof dji_glasses >/dev/null && { kill -9 $(pidof dji_glasses); sleep 1; }
    # v0.4: mod_background (fundo preto no lugar das fotos da DJI) precisa do LD_PRELOAD (troca open/openat).
    BG=; [ -f $D/ui/mods/mod_background.so ] && BG=:$D/ui/mods/mod_background.so
    LD_PRELOAD=$D/ui/libodji_loader.so:$D/ui/mods/mod_display_hook.so:$D/ui/mods/mod_input_guard.so$BG \
      ODJI_MODS_DIR=$D/ui/mods setsid /system/bin/dji_glasses -g -f >/dev/null 2>&1 </dev/null &
    sleep 10
    if pidof dji_glasses >/dev/null; then
      log "tela com mods ligada"
    else
      log "tela com mods morreu: volta para a stock"
      setprop dji.glasses_service 1
    fi
  else
    log "mods ausentes: tela stock"
  fi

  # v0.4: ajudante da troca analógico / digital pelo menu.
  [ -f $D/autostart/modo.sh ] && setsid sh $D/autostart/modo.sh </dev/null >/dev/null 2>&1 &

  # 3b) Rádio: gancho na RAM do Sparrow2 + receptor (só no modo analog).
  sleep 5
  if [ "$MODO" = digital ]; then
    log "modo digital: rádio stock (menu Analog > Vídeo analógico liga o analógico)"
  elif [ -f $D/autostart/bringup_on.sh ]; then
    /system/bin/sh $D/autostart/bringup_on.sh
    log "bringup rc=$?"
  fi
) </dev/null >/dev/null 2>&1 &

exit 0
