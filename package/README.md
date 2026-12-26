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

Na primeira vez que o port abre em um console, ele reconhece o processador e a tela e escolhe os ajustes:

| Processador | Resolução | Ajustes |
|---|---|---|
| RK3562 (RG52 Mini), RK3566, RK3568, RK3576, RK3588, RK3399 | a da tela, até 1280x720 | nível 2 com reflexo, cores modernas, asfalto nítido e desfoque de velocidade |
| RK3326 (R36S) e os que não estão na lista | a da tela, até 480 linhas | nível 1 sem reflexo, tudo no mínimo, com as mesmas cores e iluminação |

O RG52 Mini é o console de teste; no R36S, um jogador relatou 20 a 25 FPS com uma versão anterior. Depois da primeira vez vale o que você mudar. Se o cartão for para outro console, o port guarda os ajustes
do anterior em `nfsmw-<console>.cfg` e os traz de volta quando o cartão voltar.

Para mudar à mão, edite `nfsmw.cfg` na pasta do jogo:

- `NFSMW_DEVICE`: o console em que os ajustes valem; o port preenche. Apague o valor para ele escolher tudo de novo.

- `NFSMW_VIDEODRIVER`: `kmsdrm` (padrão, a tela fica só para o jogo) ou `wayland` (não testado).
- `NFSMW_FPS`: `30` (padrão), `0` (sem limite) ou `60`. Com 30 o console esquenta menos e o jogo fica mais estável. O menu do port troca entre sem limite e 30 na hora.
- `NFSMW_PACE`: ritmo dos quadros, `1` (padrão) mantém cada quadro o mesmo tempo na tela, `0` livre.
- `NFSMW_TEXTS`: `pt` (padrão, textos e legendas em português) ou `en` (como no jogo original, sem as legendas a mais).
- `NFSMW_CORES`: núcleos usados, `15` (padrão, os quatro) ou `14` (deixa o núcleo 0 livre).
- `NFSMW_RENDER`: `1280x720` (padrão). Valores menores, como `960x540` ou `640x480` (4:3, com barras), dão mais quadros por segundo.
- `NFSMW_EDGE_BLUR`: desfoque de velocidade, `1` normal (padrão; `0` nos consoles fracos), `2` forte ou `0` desligado. Borra só os lados da imagem, cada vez mais entre 40 e 160 km/h. Está no menu do port e muda na hora.
- `NFSMW_COLORS`: paleta de cores, `0` original do jogo, `1` moderna (padrão, menos amarelo), `2` fria ou `3` vibrante.
- `NFSMW_LIGHTS`: luzes fortes, `0` originais, `1` suaves ou `2` mais suaves (padrão).
- `NFSMW_TEMPERATURE`, `NFSMW_SATURATION`, `NFSMW_CONTRAST` e `NFSMW_BRIGHTNESS`: ajuste fino da imagem, de `-2` a `2` (`0` normal). O padrão da temperatura é `2`, bem quente.
  Tudo isso está no menu do port, em "Cores e iluminação", e muda na hora. Para as cores do jogo original, deixe paleta e luzes em `0`.
  A luz a mais nas partes escuras da imagem e no lado do carro sem sol faz parte do port e não tem ajuste.
- `NFSMW_CAR_SHADOW_TONE`: sombra embaixo do carro: `original` (como no jogo: escura, e a calçada esconde uma parte) ou inteira, no tom `0`
  escura, `1` mais clara, `2` clara (padrão) ou `3` bem clara. Fica na mesma página do menu.
  Com `NFSMW_VISUAL_TREATMENT=0` a paleta e o ajuste fino não agem.
- `NFSMW_ANTIALIAS`: suavização de serrilhado (as escadinhas nos contornos), `0` desligada, `2` ou `4` amostras por ponto. Vem em `2`
  nos consoles fortes e desligada nos fracos. Está no menu do port e muda na hora.
- `NFSMW_ROAD_FILTER`: nitidez do asfalto à frente do carro, `0` original, `2`, `4` ou `8`. Vem em `4` nos consoles fortes e desligada nos
  fracos. Age só nas texturas do chão. Está no menu do port ("Nitidez do asfalto") e muda na hora.
- `NFSMW_DYNAMIC_RES`: resolução automática, `1` (padrão) ou `0` desligada. A cidade e os carros ficam menores só enquanto o chip de vídeo está
  perto de perder o limite de quadros; velocímetro e menus continuam no tamanho cheio. Com `NFSMW_FPS=0` ela não age.
- `NFSMW_DYNAMIC_RES_MIN`: até onde ela pode baixar, em porcentagem de cada lado da resolução escolhida: de `95` a `50`, de 5 em 5
  (padrão `75`). Em 1280x720, 75 é 960x540; em 640x480, 50 é 320x240. As duas opções estão no menu do port e mudam na hora.
- `NFSMW_SHARP_VINYLS`: vinis e pintura dos carros redesenhados com mais definição, `1` (padrão) ou `0` como no jogo original.
- `NFSMW_GRAPHICS`: nível gráfico do jogo, de `1` (mais leve) a `3`; padrão `2`.
- `NFSMW_REFLECTION`: reflexo no carro e no asfalto molhado: `1` ligado (padrão), `0` desligado, com a lataria recebendo uma luz fixa do ambiente, `2` desligado como no jogo original, com o carro bem escuro.
- `NFSMW_CAR_SHINE`: reflexo na lataria, `0` suave (padrão) ou `1` como no jogo original.
- `NFSMW_SMOKE_LIGHT`: `1` dissolve a fumaça perto da câmera (mais leve), `0` normal (padrão).
- `NFSMW_DISTANT`: objetos distantes, `0` original (padrão; `2` nos consoles fracos), `1` menos ou `2` mínimo. Tira do cenário o que aparece pequeno
  na tela: alivia o processador, mas alguns objetos surgem mais de perto.
- `NFSMW_BUTTON_ICONS`: ícones dos botões nos menus do jogo, `0` letras do console (padrão), `1` Xbox, `2` PlayStation ou
  `3` teclas do teclado, como no original.
- `NFSMW_SHOW_FPS`: contador de FPS na tela, `1` ligado ou `0` desligado (padrão).
- `NFSMW_TEXTURE_FILTER`, `NFSMW_WORLD_DETAIL` e as demais opções avançadas de vídeo do jogo: faixas em `nfsmw.cfg`; vazio
  usa o que o nível gráfico define.
- `NFSMW_MOTION_BLUR`: desfoque de movimento do próprio jogo, `0` desligado (padrão), `1` ligado, que custa uns 10% dos quadros.
- `NFSMW_SOUND_PARALLEL`: `1` (padrão) roda o som em paralelo com o jogo; `0` faz os dois se revezarem (mais lento e com estalos).
- `NFSMW_ROTATE`: `90` ou `270`, só se a tela aparecer de lado.

Dentro do jogo, **Select + o botão de cima** (X no RG52 Mini) abre um menu com os ajustes mais usados e grava as mudanças neste
arquivo. Na corrida, o jogo é pausado antes. **Select + R3** liga e desliga só o contador de FPS.

Na corrida, o **botão de cima** (X no RG52 Mini) aciona o Speedbreaker. Nos menus, o **analógico direito** move a seta do mouse
e o **R3** clica enquanto ela está na tela; alguns segundos parada, ela some e o R3 volta a abrir o teclado na tela.
No mapa, o **direcional para os lados** dá zoom, e **L2 e R2** trocam a lista ao lado.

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
