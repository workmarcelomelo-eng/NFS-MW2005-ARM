# Need for Speed: Most Wanted no RG52 Mini (dArkOS, ROCKNIX / PortMaster)

Este pacote roda o NFS Most Wanted (PC, 2005) no AISLPC RG52 Mini com dArkOS ou ROCKNIX.
O jogo não vem no pacote. Você precisa ter a sua própria cópia do jogo para PC.

## O que você precisa

- RG52 Mini com dArkOS ou ROCKNIX (fork AveyondFly) e o cartão SD com a pasta `roms/ports/`.
- Os arquivos do jogo para PC, copiados da sua instalação: `speed.exe`, `GLOBAL/`, `CARS/`, `TRACKS/`, `SOUND/`.
- O binário `nfsmw.aarch64` (gerado a partir do seu `speed.exe`; não é distribuído aqui).

## Instalação

1. Copie esta pasta para `roms/ports/nfsmw/` no cartão SD. O resultado deve ter:

   ```
   roms/ports/nfsmw/
     NFSMW.sh
     check_gamedata.sh
     port.json
     nfsmw.cfg
     nfsmw.gptk
     nfsmw.aarch64
     gamedata/
       speed.exe
       GLOBAL/
       CARS/
       TRACKS/
       SOUND/
   ```

2. Copie os arquivos do seu jogo para `roms/ports/nfsmw/gamedata/`. Os nomes não precisam ser exatos em maiúsculas e minúsculas.

3. Se o menu do PortMaster não listar o jogo, mova `NFSMW.sh` para `roms/ports/` e deixe a pasta `nfsmw/` ao lado dele. O launcher procura o jogo nos dois lugares.

## Verificar os arquivos antes de jogar

O launcher roda `check_gamedata.sh` antes de abrir o jogo. Se algo estiver faltando, ele mostra a lista e não abre o jogo. Para testar à mão:

```
bash /storage/roms/ports/nfsmw/check_gamedata.sh /storage/roms/ports/nfsmw/gamedata
```

Saída com exit 0 significa que está tudo presente.

## Configuração

Edite `nfsmw.cfg` na pasta do jogo:

- `NFSMW_VIDEODRIVER`: `kmsdrm` (padrão, a tela fica só para o jogo) ou `wayland` (não testado).
- `NFSMW_FPS`: `30` (padrão), `0` (sem limite) ou `60`. Com 30 o console esquenta menos e o jogo fica mais estável. O menu do port troca entre sem limite e 30 na hora.
- `NFSMW_PACE`: ritmo dos quadros, `1` (padrão) mantém cada quadro o mesmo tempo na tela, `0` livre. O menu do port muda na hora.
- `NFSMW_TEXTS`: `pt` (padrão, textos e legendas em português) ou `en` (como no jogo original, sem as legendas a mais).
- `NFSMW_CORES`: núcleos usados, `15` (padrão, os quatro) ou `14` (deixa o núcleo 0 livre).
- `NFSMW_RENDER`: `1280x720` (padrão). Valores menores, como `960x540` ou `640x480` (4:3, com barras), dão mais quadros por segundo.
- `NFSMW_FSR`: ampliação da imagem quando `NFSMW_RENDER` é menor que a tela, `0` simples (padrão) ou `1` FSR 1 (contornos mais nítidos, mas no RG52 Mini tira uns 20% do FPS). O menu do port muda na hora.
- `NFSMW_COLORS`: paleta de cores, `0` original do jogo, `1` moderna (padrão, menos amarelo), `2` fria ou `3` vibrante.
- `NFSMW_LIGHTS`: luzes fortes, `0` originais, `1` suaves (padrão) ou `2` mais suaves.
- `NFSMW_TEMPERATURE`, `NFSMW_SATURATION`, `NFSMW_CONTRAST` e `NFSMW_BRIGHTNESS`: ajuste fino da imagem, de `-2` a `2` (`0` normal).
  Tudo isso está no menu do port, em "Cores e iluminação", e muda na hora. Para a imagem do jogo original, deixe paleta e luzes em `0`.
- `NFSMW_CAR_SHADOW`: sombra embaixo do carro com um lado na calçada: `1` inteira (padrão), `0` como no jogo original, em que a calçada esconde uma parte. Fica na mesma página do menu.
- `NFSMW_CAR_SHADOW_TONE`: tom dessa sombra: `0` original (escura), `1` mais clara, `2` clara (padrão), `3` bem clara. Fica na mesma página do menu.
  Com "Tratamento de cor" em Baixo (opções avançadas de vídeo) esses ajustes não agem.
- `NFSMW_GRAPHICS`: nível gráfico do jogo, de `1` (padrão, mais leve) a `3`.
- `NFSMW_REFLECTION`: reflexo no carro e no asfalto molhado: `1` ligado (padrão), `0` desligado, com a lataria recebendo uma luz fixa do ambiente, `2` desligado como no jogo original, com o carro bem escuro.
- `NFSMW_CAR_SHINE`: reflexo na lataria, `0` suave (padrão) ou `1` como no jogo original.
- `NFSMW_SMOKE_LIGHT`: `1` dissolve a fumaça perto da câmera (mais leve), `0` normal (padrão).
- `NFSMW_DISTANT`: objetos distantes, `0` original (padrão), `1` menos ou `2` mínimo. Tira do cenário o que aparece pequeno
  na tela: alivia o processador, mas alguns objetos surgem mais de perto.
- `NFSMW_BUTTON_ICONS`: ícones dos botões nos menus do jogo, `0` letras do console (padrão), `1` Xbox, `2` PlayStation ou
  `3` teclas do teclado, como no original.
- `NFSMW_SHOW_FPS`: contador de FPS na tela, `1` ligado ou `0` desligado (padrão).
- `NFSMW_TEXTURE_FILTER`, `NFSMW_WORLD_DETAIL` e as demais opções avançadas de vídeo do jogo: faixas em `nfsmw.cfg`; vazio
  usa o que o nível gráfico define.
- `NFSMW_MOTION_BLUR`: desfoque de movimento do próprio jogo, `0` desligado (padrão), `1` ligado, que custa uns 10% dos quadros.
- `NFSMW_SOUND_PARALLEL`: `1` (padrão) roda o som em paralelo com o jogo; `0` faz os dois se revezarem (mais lento e com estalos).
- `NFSMW_ROTATE`: `90` ou `270`, só se a tela aparecer de lado.

Dentro do jogo, **Select + o botão de cima** (X no RG52 Mini) abre um menu com esses ajustes e grava as mudanças neste
arquivo. Na corrida, o jogo é pausado antes. **Select + R3** liga e desliga só o contador de FPS.

## Botões nos menus do jogo

O jogo pede teclas de teclado; o port mostra e usa o botão do console no lugar. A mesma função pode ter outro texto
em cada tela.

| Botão | Tecla do jogo | O que faz |
|---|---|---|
| B (baixo) | Enter | Aceitar, continuar, adicionar ao carrinho |
| A (direita) | Esc | Voltar, cancelar |
| X (cima) | 1 | Estatísticas, padrão, vender ou apagar, limpar carrinho |
| Y (esquerda) | 2 | Tutorial, desafiar rival, marcar item do carrinho |
| R1 | 3 | Mostrar o carro (Showcase) |
| START | 4 | Ver carrinho, nas telas de peças e pintura; na pausa, volta à corrida |
| L2 e R2 | 9 e 0 | Zoom no Showcase |
| L1 e L3 | M e T | Funções extras de algumas telas |
| Direcional | Setas | Escolher; girar o carro no Showcase |

Na corrida, "Enter" é o direcional para cima e "Esc" é o START, e os ícones acompanham. A tela inicial também pede o botão de aceitar
("Aperte B para continuar") no lugar do clique do mouse.

## Log e problemas comuns

- `log.txt` na pasta do jogo guarda a saída da última execução e `log.prev.txt` a da anterior. Se o cartão estiver cheio ou somente leitura, o launcher avisa com a linha `aviso:` e grava o log em `/tmp/nfsmw-log.txt`. O jogo continua rodando com os padrões.
- Faltam arquivos do jogo: o launcher lista os nomes que faltam e não abre o jogo.
- Sem controle: use o teclado (ou o atalho do PortMaster) para os menus. Um controle conectado depois também deve funcionar sem reiniciar.
- Sem som: o áudio usa ALSA. Se o dispositivo não existir, o jogo segue sem som.
- Para sair: SELECT + START (perfil `nfsmw.gptk`).

## Estado do projeto

Testado no RG52 Mini com dArkOS e ROCKNIX: menus, corrida rápida, vídeos, perfil salvo e o começo do modo carreira. O pacote não altera os arquivos do jogo e não contém código para contornar a proteção do disco. Compilação, licença e números de desempenho: README na raiz do repositório.
