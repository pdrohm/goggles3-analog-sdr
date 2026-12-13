# v0.4 (candidata): troca analógico / digital pelo menu, sem o Mac

- Menu Analog > "Vídeo analógico": se o rádio está no digital, liga o analógico na hora (~15 s, só RAM).
- Menu Analog > "Voltar ao digital (reinicia)" > "Sim": guarda o modo digital e reinicia o óculos.
- A partida lembra o último modo (odji/modo; sem o arquivo = analog, como antes). odji/autostart-off continua desligando tudo.
- O menu só escreve odji/modo.req; quem age é autostart/modo.sh (root, ligado pelo persist.sh).

Build do menu (Mac): NDK 28.1.13356709, aarch64-linux-android28-clang -O2 -Wall -Wextra -fPIC -fvisibility=hidden
-I../.. -DODJI_LOADER -DODJI_TARGET_G3 -shared  (com o fonte antigo este comando reproduz o 7451154d do óculos byte a byte).
Teste no Mac: sh test_modo.sh  (21 checagens, comandos do óculos falsos).
Não testado no óculos ainda: a tela com mods durante o voo digital; o comando reboot no óculos; a página de confirmação.
