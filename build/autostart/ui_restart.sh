#!/system/bin/sh
# Goggles 3 analógico v0.4: reabre a tela (dji_glasses) com os mods, como o persist.sh faz na partida.
# O modo.sh chama isto ao ligar o analógico, depois de escrever odji/bg.conf (fundo preto): a DJI só lê a
# foto de fundo quando a tela abre.  Se a tela nova morrer em 10 s, volta para a tela stock.
# Não mexe nos arquivos de estado do vídeo (video-stop, sdr-view-off): o menu cuida deles.
D=/data/local/tmp/odji
[ -f $D/ui/libodji_loader.so ] && [ -f $D/ui/mods/mod_menu_inject.so ] || exit 2
setprop dji.glasses_service 0
kill $(pidof dji_glasses) 2>/dev/null
i=0; while pidof dji_glasses >/dev/null && [ $i -lt 50 ]; do sleep 0.1; i=$((i+1)); done
pidof dji_glasses >/dev/null && { kill -9 $(pidof dji_glasses); sleep 1; }
BG=; [ -f $D/ui/mods/mod_background.so ] && BG=:$D/ui/mods/mod_background.so
LD_PRELOAD=$D/ui/libodji_loader.so:$D/ui/mods/mod_display_hook.so:$D/ui/mods/mod_input_guard.so$BG \
  ODJI_MODS_DIR=$D/ui/mods setsid /system/bin/dji_glasses -g -f >/dev/null 2>&1 </dev/null &
sleep 10
pidof dji_glasses >/dev/null && exit 0
setprop dji.glasses_service 1
exit 1
