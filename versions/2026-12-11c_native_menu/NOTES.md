# Menu nativo ODJI no Goggles 3 (2026-12-11)

Linha "ODJI" no menu lateral da DJI. OK nela abre uma página desenhada pela
própria interface da DJI (classe DuThemedControlsLevel2Menu):
Vídeo analógico, Banda, Canal, Buscar canais, Fechar vídeo analógico.
Banda e Canal abrem listas da DJI; a escolha manda
`set-mode analog band X ch N freq F` para `odji/analog.cmd` e fica salva em
`odji/menu-page.state`.

Enquanto o menu da DJI está aberto, o vídeo analógico (sdr-view) pausa
(`odji/sdr-view-off`); ao fechar o menu, o vídeo volta, a não ser que
"Fechar vídeo analógico" tenha criado `odji/video-stop`.

Build (Mac):
    export PATH=~/Library/Android/sdk/ndk/28.1.13356709/toolchains/llvm/prebuilt/darwin-x86_64/bin:$PATH
    cd build/mods3x/mods/menu-inject
    aarch64-linux-android28-clang -O2 -Wall -Wextra -fPIC -fvisibility=hidden -I../.. \
      -DODJI_LOADER -DODJI_TARGET_G3 -shared -o ../../build/mod_menu_inject.so menu_inject.c

Óculos (só RAM):
    D=/data/local/tmp/odji
    adb push mod_menu_inject.so $D/ui/mods/ ; chmod 755
    touch $D/menu-inject-on $D/menu-page-on
    reiniciar a interface com o mesmo runcon ... LD_PRELOAD=... dji_glasses -g -f

Testes: `touch $D/ui-shot-on` antes de iniciar a interface liga a captura;
`touch $D/ui-shot` grava `ui-shot-N.raw` (1920x1080 BGRA = tela da DJI).

Atualização: a linha se chama "Analog", fica na última posição (abaixo de "Mais")
e usa o ícone da DJI `DuImageQuickBarWifiScreen` (tela com ondas). Outro ícone:
escrever o nome do recurso em `odji/menu-icon` e reiniciar a interface.
Cuidado: reiniciar a interface muitas vezes seguidas (menos de 30 s cada) liga a
proteção do loader (`odji/DISABLED`); apagar `odji/DISABLED` e `odji/state`.
