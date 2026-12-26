# Desempenho (frame rate) no RG52 Mini

Este arquivo junta o que foi medido e mudado para subir o frame rate do port de NFS Most Wanted
(speed.exe, build 19 Out 2005) no RG52 Mini (RK3562, Mali-G52, 2 GB, tela 1280x720 em paisagem,
ROCKNIX). Aqui ficam os números e a ordem das mudanças.

Os códigos de commit citados são do histórico interno de desenvolvimento, que não foi publicado.

## Como medir

Linhas de log que o port imprime no aparelho (arquivo `/storage/roms/ports/nfsmw/log.txt`):

| Linha | O que mostra |
|---|---|
| `Guest D3D9 frame=N X FPS over Y seconds` | frame rate a cada 600 frames |
| `[NFSMW HITCH] frame=N ... game: sync K (M calls)` | quanto da thread de jogo ficou esperando a thread de render |
| `[D3D9 queue] per frame: queued= filtered= sync= effect queued= answered=` | comandos D3D9 por quadro e quantos ainda são síncronos |
| `[D3D9 queue] synchronous calls per frame by method` | quais métodos ainda bloqueiam, por quadro |
| `[NFSMW PRESENT] ... ms/frame: render thread waited for a free buffer, presenter waited for the GPU, blit + swap` | tempo de apresentação |
| `[NFSMW PERF] process CPU ... ms/frame; threads (ms/frame): ...` | CPU por thread |
| `[NFSMW PERF] GL state calls N/frame requested, M/frame reached the driver` | chamadas GL pedidas e as que chegam ao driver |
| `[NFSMW PERF] buffer updates ...` | atualizações de buffer por quadro |

Chaves de ambiente para A/B no aparelho: `NFSMW_ASYNC_EFFECT=0` volta ao caminho síncrono dos
efeitos D3DX (ver abaixo).

## Linha do tempo

### 1. Ponto de partida (corrida)

- Sintoma no aparelho: 3,8 a 11 fps na corrida. A thread de jogo gastava 143 a 163 ms por quadro,
  quase tudo esperando a thread de render (`game: sync 137 (9638 calls)`).
- Causa: cada chamada `ID3DXEffect` (kind 16, `runtime/guest/d3dx_effect.cpp`) era síncrona. Cada uma
  esperava a thread de render drenar a fila e só então executava. Eram cerca de 550 chamadas por quadro
  no menu e cerca de 9.600 numa cena de corrida completa. Os métodos mais frequentes eram os setters de
  constantes (SetVector, SetMatrix, SetFloat, SetInt), SetTexture e os comandos CommitChanges, BeginPass
  e EndPass.

### 2. Fila de efeitos (corrida)

- Mudança: os setters e os comandos de passe viram comandos `OpEffect` na mesma fila dos comandos D3D9,
  executados em ordem pela thread de render. Respostas (GetParameter, GetTechnique, GetPass,
  GetCurrentTechnique) são respondidas na thread de jogo, sem entrar na fila.
  Commits: `bbac8f1` (setters e comandos de passe na fila), `8999852` (estados de cada passe em uma
  viagem à thread de render), `221408a` (lista de estados reutilizada enquanto nada mudou),
  `4a2660f` (expressão de estado reavaliada só quando um parâmetro lido foi escrito).
- Medição no aparelho depois da mudança (último log, build `e67e713`):
  `[D3D9 queue] per frame: queued=2835 filtered=167 sync=6.0 effect queued=5113.0 answered=8.0`.
  Ou seja, de ~9.600 chamadas síncronas por quadro na corrida para cerca de 6.
- Medição em qemu (llvmpipe, não representa o aparelho): 9.600 para 14 chamadas síncronas por quadro
  na cena completa. Está só como referência.

### 3. Apresentação e buffer de back

- `9201459`: o back buffer do jogo fica em 640x480 e é ampliado com barras laterais na apresentação
  (`kGuestBackBuffer`, `kGuestResolution` em `runtime/common/guest_resolution.h`). Menos pixels
  preenchidos pela cena do jogo.
- `1cc4682` e `f08ce14`: diagnóstico de travamento e chamadas de efeito executadas em linha na thread
  de render.

### 4. Leitura de estado do jogo

- `b624f44`: a leitura do estado de fluxo do jogo (menu ou corrida) deixou de percorrer os mapas de
  páginas do guest a partir das threads do host. Isso evitou acesso à memória do guest fora da
  máquina.

### 5. Estado atual medido

Último log do aparelho (build `e67e713`, corrida após a intro):

| Medida | Valor |
|---|---|
| Frame rate na corrida | 18 a 29 fps; 25 fps estável em boa parte da corrida (quadros 3.700 a 6.100) |
| Frame rate no menu | 55 fps (quadro 720) |
| Chamadas síncronas D3D9 por quadro | 6 |
| Comandos D3D9 na fila por quadro | 2.835 (167 filtrados) |
| Comandos de efeito na fila por quadro | 5.113 |
| CPU do processo | 63,4 ms por quadro |
| CPU da thread de render | 32,1 ms por quadro |
| CPU da thread de jogo | 18,1 ms por quadro |
| Chamadas GL pedidas / que chegam ao driver | 29.212 / 4.077 por quadro |
| Atualizações de buffer | 18 por quadro, 11,6 KB por quadro |

Leitura: a thread de render é a mais cara (32 ms), mas o quadro levava 40 ms porque as duas threads não
rodavam de fato em paralelo. No log de 20/12 (`[NFSMW WAIT]`, mesmo build) a thread de jogo usava 18,0 ms de
CPU e esperava 18,9 ms nas 6 chamadas síncronas, e a de render ficava 6,3 ms parada. A GPU estava em
28 a 30% de carga: baixar a resolução não ajuda. A diferença entre 29.212 chamadas GL
pedidas e 4.077 que chegam ao driver mostra que a deduplicação de estado já corta a maior parte.

### 6. As 6 chamadas síncronas restantes

- `Issue` e `GetData` das consultas de evento (3 por quadro): a camada GLES não faz nada nelas e sempre
  responde "pronto", então a resposta sai na thread de jogo.
- `StretchRect` (1 por quadro): entra na fila, com os retângulos copiados. Chamada que falharia continua síncrona.
- Lock e Unlock de textura (2 por quadro): o jogo reabre por inteiro, com flags 0, uma textura de 32 bits. A
  camada GLES informa toda textura como `D3DPOOL_DEFAULT`, e por isso o caminho assíncrono a recusava. Agora o
  port guarda uma cópia do lado do jogo a partir da segunda abertura. Se outra coisa puder escrever na
  textura (superfície entregue, `UpdateTexture`, mipmaps gerados), ela volta ao caminho síncrono. Regras em
  `runtime/common/relock_policy.h`, com teste em `tests/runtime/test_relock_policy.cpp`.
- `NFSMW_ASYNC_TEX=0` desliga só a parte das texturas.
- Efeito no aparelho: ainda não medido. Conferir `sync=` perto de 0 em `[D3D9 queue]` e `sync calls` perto de
  0 em `[NFSMW WAIT]`. O quadro deve se aproximar do tempo da thread de render (cerca de 32 ms, 30 fps).

### 7. Limpeza do código

- Removido o que o build não usava (camada Android, sondas de GPU) e o código morto nos arquivos compilados.

### 8. Estados de passe dos efeitos

- Os estados de um passe só são refeitos quando muda um parâmetro que os afeta (`fba238c`).
- Corrida no aparelho, depois da mudança: cerca de 42 ms com ~1.000 desenhos, 46 ms com ~1.090 e 33 ms com 737.
  Praticamente sem ganho sobre a versão anterior.
- Menu, sem captura de quadros: 17,5 a 20 ms por quadro, com engasgos de 84 a 145 ms só nas trocas de tela.

### 9. Carro sem lataria (não era desempenho)

- Sintoma: a corrida rápida abria com o BMW do menu sem a lataria. Visto primeiro no emulador.
- Causa: na tela de resumo (`sub_007B4580`) o sorteio conta 30 quadros, mas o botão de aceitar abre por tempo. Com
  o jogo lento dá para aceitar no meio do sorteio, e o jogo copia as peças guardadas antes em `0x9BA088`.
- Não tem relação com o envio adiado de texturas: com `NFSMW_ASYNC_TEX=0` o defeito é igual.
- Correção: `runtime/common/quick_play.h` termina o sorteio antes de aceitar, com o carro e a pista da tela.
- Reproduzido e conferido no aparelho desacelerando a tela de resumo de propósito.

### 10. Asfalto preto nas ruas com sombra de prédio

- Defeito antigo, anterior às otimizações, visto no aparelho. Repete sempre na pista "Sprint, Diamond & Union".
- O asfalto é desenhado certo (pixel 139,121,76) e depois a malha de sombra dos prédios o cobre de preto (4,4,5).
- Causa: essa malha usa um shader ps_1_1 com alfa = textura (0,6) x 0,9 x c1.w, e c1.w é 2 no bytecode. O Direct3D limita
  as constantes de ps_1_x a [-1, 1]; o tradutor (MojoShader) não limitava, então o alfa passava de 1 em vez de 0,54.
- Correção: `mojoshader_profile_glsl.c` limita as constantes de ps_1_x, as do bytecode e as que o jogo envia. Teste:
  `ShaderConstants.PixelShader1ConstantsAreLimitedToOne`.
- Conferido no aparelho: mesma rua com asfalto visível e sombra suave; Ocean Hills (sol) e menu sem defeito visível.
- Diagnósticos novos, desligados por padrão, com `NFSMW_TRACE_FRAME=n`: `NFSMW_TRACE_PIXEL=x,y` (qual draw mudou a cor de um
  pixel) e `NFSMW_TRACE_INPUTS=a-b` (constantes, vértices e texturas dos draws).

### 11. Onde vai o tempo na corrida (só medição, build `f9740a7`)

Aparelho com CPU em 2,0 GHz, sem captura de quadros. Cada comando GL foi cronometrado por uma biblioteca carregada só no teste;
a CPU foi amostrada com `perf` (4,7 s de corrida, 11.762 amostras). As duas medidas concordam: ~20 ms por quadro no driver.

Cena pesada (43 ms por quadro, 23 FPS, ~1.150 desenhos), thread de render sem folga:

| Parte da thread de render | ms por quadro |
|---|---|
| Driver Mali | 20 |
| Efeitos D3DX (MojoShader) | 7,4 |
| libc (parte é cópia de memória) | 6 |
| Camada D3D9 para GL | 5,2 |
| Fila, kernel e resto | 4,7 |

- Dentro do driver, 15,3 ms são `glDrawElements` e `glDrawArrays`: ~13 us por desenho, e ~9 us mesmo quando quase nada muda.
  `glBindBuffer` custa 1,0 ms, `glBindTexture` 0,8, `glBindFramebuffer` 0,9, `glVertexAttribPointer` 0,5 (3.000 chamadas).
- ~290 desenhos por quadro só trocam buffer ou posição no buffer (candidatos a união); ~330 só trocam constantes.
- A thread de jogo gasta ~28 ms na mesma cena e chegou a ~50 ms em outra, com ~1.350 a 1.600 desenhos (16 FPS).
- Ajuste sobre 20 janelas de 120 quadros: render = 8,0 + 0,032 x desenhos; jogo = 8,2 + 0,030 x desenhos (ms).
- A GPU fica entre 24 e 50% de carga. O limite é a CPU; baixar a resolução não ajuda.
- Detalhe gráfico do jogo: `WorldLod`, `CarLod`, `ShadowDetail`, `RoadReflection`, `MotionBlur` e `OverBright` já estão em 0.
- Queda vista só no teste: trocar todos os carros por `bmwm3gtr` na memória fecha o jogo segundos depois da largada, na
  biblioteca de som (`sub_0081A52C`, 3 de 3). Com os carros originais não ocorreu em 3 corridas de 35 a 48 s.

### 12. Driver em thread própria, nível gráfico 3 e 1280x720

**Thread do driver** (`dc6b5f6`). Os comandos GL vão por uma fila para a thread `gl`, dona do contexto. Mesmo build, 640x480,
nível 1, carro parado: sem ela 37,1 ms (993 desenhos); com ela 29,7 ms (1.208 desenhos). Nenhuma espera por resposta na corrida.
`NFSMW_GL_THREAD=0` desliga.

**Nível gráfico.** Sem registro do Windows, o jogo detectava a placa e ficava no nível 1. Agora recebe as opções do nível 3 da
tabela dele (`graphics_level.h`): mais detalhe no mundo, reflexo no asfalto e nos carros, filtro de textura.
`NFSMW_GRAPHICS=1`, `2` ou `3`.

**1280x720.** O jogo recebe o tamanho de render como resolução da corrida (`sub_006C27D0`). A imagem 3D fica na proporção certa
e ocupa a tela toda, com menos campo vertical que em 4:3; os mostradores e menus ficam 1/3 mais largos. `NFSMW_RENDER=LxA` muda;
`NFSMW_ASPECT=4:3` volta a 640x480.

**Ajustes para a GPU**, comparados dentro da mesma corrida, carro parado, 1280x720, nível 3:

| Ajuste | Antes | Depois |
|---|---|---|
| Objetos opacos sem `discard` no shader | 49,3 ms | 44,4 ms |
| Profundidade descartada no fim do quadro | 49,3 ms | 48,6 ms |
| Três buffers de tela em vez de dois (outra cena) | 38,2 ms | 35,3 ms |

`NFSMW_PASS_LOG=<quadro>` lista os passes de um quadro e o tempo de cada um. O desenho do mundo domina; os passes extras somam
pouco. Usar os quatro núcleos (`NFSMW_CORES=15`) não mudou o tempo com o carro parado.

**Carro andando** (~25 s por corrida; as pistas sorteadas foram diferentes, então compare linhas com desenhos parecidos):

| Configuração | ms por quadro | FPS | Desenhos | Thread de jogo | GPU |
|---|---|---|---|---|---|
| Versão anterior (640x480, nível 1) | 34,2 | 29,2 | 567 | 29,0 ms | 32% |
| Nova, 640x480, nível 1 | 32,9 | 30,3 | 734 | 27,5 ms | 33% |
| Nova, 854x480, nível 3 | 51,3 | 19,5 | 1.106 | 41,6 ms | 37% |
| Nova, 960x540, nível 3 | 59,7 | 16,7 | 1.392 | 47,3 ms | 36% |
| Nova, 1280x720, nível 3 (padrão) | 39,6 | 25,3 | 689 | 31,0 ms | 65% |

A corrida em 1280x720 gravava imagens, o que causa alguns engasgos. Menu em 1280x720: 60 FPS.

### 13. Onde vai o tempo da thread de jogo (só medição, build `78224a6`)

1280x720, nível 3, carro andando, `perf` a 997 Hz com cadeia de chamadas por 14 s (203 quadros, cena pesada:
69 ms por quadro, 700 a 1.500 desenhos). A thread de jogo usou 52 ms de CPU por quadro:

| Parte | ms por quadro | Do jogo | Do port |
|---|---|---|---|
| Montar a cena (`sub_006E7220`) | 30 | 17 | 13 |
| Simulação (`sub_00642DB0`, vários passos por quadro) | 17 | 15 | 2 |
| Resto | 6 | 4,5 | 1,5 |

- Custo do port: cerca de 8 ms para pôr comandos D3D9 e de efeito na fila (`rt::push`, `queueEffectCall`,
  `d3dDispatchFromCallVa`) e cerca de 5 ms procurando o destino de chamadas indiretas (`recomp_lookup*`).
- O resto está espalhado: a função mais cara do jogo, `sub_006E0200` (laço de desenho), tem 4% de tempo próprio.
- A simulação cresce com a duração do quadro (14,6 para 19,4 amostras entre quadros de 50 e de 80 ms): quadro
  lento faz mais passos, o que o deixa ainda mais lento.

**A espera que faltava explicar.** A thread de jogo e a de som (`g6`, entrada `00820bd7`) se revezam na trava
`MachineMutex`: enquanto o som mistura (rajadas de 3,5 ms, ~3,5 por quadro), o jogo dorme. Não é falta de núcleo:
1 a 3 ficam em 66% de uso. O port já sabe rodar threads do jogo em paralelo, mas só as de
`NFSMW_PARALLEL_THREADS`, vazia no Most Wanted. Uma corrida de teste com cada opção (pistas diferentes):

| | Padrão | `NFSMW_PARALLEL_THREADS=820BD7` |
|---|---|---|
| Espera pela trava (`guest machine`, último trecho) | 7,8 ms | 0,8 ms |
| Tempo dormindo da thread de jogo | 16% | 5% |
| Quadro fora da CPU da thread de jogo (média) | 10,8 ms | 4,2 ms |
| Trecho de ~600 desenhos | 47,6 ms | 33,7 ms |
| Média da corrida | 49,7 ms (873 desenhos) | 31,9 ms (617 desenhos) |

O ganho atribuível à mudança é a espera, uns 7 ms por quadro; o resto da diferença vem da pista. Ligado por
padrão depois desta medição (seção 14). Risco: o código convertido não tem barreiras de memória e o ARM não ordena escritas como o
x86, então threads que trocam dados por memória comum podem falhar (já ocorreu com o decodificador de filme). O
teste rodou 76 s sem erro no log, mas o som não foi ouvido e a estabilidade em sessão longa não foi testada.

### 14. Som em paralelo e fim dos estalos

A thread de som (entrada `00820bd7`) agora roda em paralelo com a de jogo por padrão. `NFSMW_SOUND_PARALLEL=0`
(em `graficos.cfg` no console, `nfsmw.cfg` no pacote) volta ao revezamento. Medido no console, gravando a saída de
som (`pw-record` no monitor da saída) do menu até a corrida:

| Corrida | Estalos na corrida | Som velho repetido no carregamento |
|---|---|---|
| Revezando, 2 gravações de ~25 s | 58 e 155 | 2,5 e 3,5 s |
| Em paralelo, 3 gravações de ~25 s | 0 a 2 | 0 a 0,5 s |
| Em paralelo, versão final, 4 min | 0 | 0 |
| Versão final com `NFSMW_SOUND_PARALLEL=0`, só o início | 3 | 2,0 s |

- Os estalos são picos de 1 a 2 amostras no som que o jogo mistura, só quando as threads se revezam. A causa exata
  dentro do revezamento não foi achada; pode haver o mesmo defeito em outras threads que ainda se revezam.
- O jogo grava só 30 a 45 ms à frente do cursor de escrita que o port informa. A leitura anda em saltos de até 43 ms
  e a thread de som volta a cada 50 a 60 ms, então a folga podia acabar. O cursor passou de 50 para 120 ms à
  frente (`NFSMW_AUDIO_LEAD`, em ms); o som sai cerca de 70 ms mais tarde.
- O log ganhou a linha `[NFSMW AUDIO] late ...` a cada 120 quadros: som repetido por atraso, menor folga, maior
  intervalo entre gravações. Teste em `tests/runtime/test_audio_lead.cpp`.
- Na corrida de 4 min o carro ficou quase parado numa cena de ~950 desenhos, a 18 FPS com a GPU em 96%. O script de
  teste não fixa a GPU no máximo (o lançador fixa), então falta medir se a GPU também limita no uso normal a 720p.

## Próximos passos (não feitos)

1. ~~Baratear a procura de chamadas indiretas e a fila de comandos~~: feito, seção 16.
2. Unir desenhos seguidos que só trocam buffer ou posição, e reduzir o custo por desenho nos efeitos e na thread de jogo.
3. Remover os diagnósticos antigos do caminho quente (`shadowDiag*`, `AUDIO_DIAG`,
   `NFSMW_DRAW_STATS`, `PERF/PRESENT/HITCH`) quando não forem mais necessários. Eles também custam
   tempo.

## Não verificado

- Não medi o efeito de cada commit separadamente no aparelho; os números acima são do último build.
- Os números de qemu não dizem nada sobre o tempo de quadro no aparelho.
- O FPS de menu (55) foi medido em um momento só.

## Relacionados

- Áudio (`2b42a84`, `e67e713`) não tem efeito medido em frame rate.

## 15. Estalos no som do motor (20/12/2026)

A seção 14 atribuiu os estalos ao revezamento da thread de som. Estava errado ou incompleto: eles dependem do carro.
O decodificador do motor (`0x004E1740`) guarda cada amostra com `fistp word` e testa `0x8000`, o valor que o x87 grava
quando o número não cabe em 16 bits, para limitar a amostra. O código gerado usava `(int16_t)`, que dá a volta: a
amostra mais alta virava um estalo. 118 dos 160 arquivos `.gin` passam do limite (VW Cabriolet 33 amostras, Honda S2000
APEX 14; G35 e Protege Ramp nenhuma). Era o único `fistp word` do jogo.

Correção: `fp_to_int16` em `recomp_types.h` e no gerador (`patches/pcrecomp/0017`). Corrida automática com o motor do
VW em todos os carros, saltos isolados na saída do sistema: antes 29, depois 0 e 0.

Continua em aberto: a mistura do próprio jogo passa de 16 bits em trechos altos (pico 57078 em uma corrida) e é cortada
em `0x00825957`, como no original.

## 16. Atalho de chamadas indiretas e fila em lotes (20/12/2026)

- **O atalho nunca funcionou no MW.** Cada chamada indireta guarda o último destino, mas só se o endereço couber em 32
  bits. O executável era gerado como PIE (endereços altos), então toda chamada fazia a busca completa. Agora é ligado
  com `-no-pie`; `tests/link_check.sh` confere. O resto da busca saiu dos pontos de chamada (`nfs_icall_miss`,
  `icall_cache.h`): o código encolheu de 63 para 56 MB.
- **Fila do jogo para a thread de render** (`ring_head.h`): avisar a cada comando fazia o núcleo esperar a memória
  (uma instrução com 6,7% do tempo da thread). Agora avisa a cada 32, com busca antecipada. `rt::push`: 8,3% para 1,7%.
- Matrizes D3DX em 4 faixas (`mat4.h`, mesmos resultados bit a bit), atalho direto para chamadas de efeito,
  `-mcpu=cortex-a53`.

Corridas automáticas, carro andando, 1280x720, nível 3. As pistas mudam: valores levados a 1.100 desenhos por uma reta comum.

| Versão | Thread do jogo | Quadro | Trechos |
|---|---|---|---|
| Antes | 34,4 ± 1,1 ms | 45,3 ± 2,6 ms | 9 |
| Só `-no-pie` | 30,6 ± 1,7 ms | 37,0 ± 1,8 ms | 14 |
| Tudo | 29,6 ± 1,1 ms | 37,8 ± 1,0 ms | 16 |
| Tudo + PGO do GCC | 29,5 ± 0,8 ms | 36,7 ± 1,1 ms | 10 |

- O PGO não passou da margem de erro e ficou de fora.
- 960x540 não ajudou com o carro andando (33 a 40 ms): quem limita aí é a thread do jogo. Com o carro parado limita a GPU
  (90% ou mais).
- A thread do jogo executa ~0,35 instrução por ciclo: ~1/3 do tempo espera código e ~1/4 espera dados da memória.
- Corrida de ~3 min na versão final: média de 31,8 FPS (25 a 39), nenhum estalo na gravação, sem erro no log.

## 17. Nível 1 com reflexo, lataria estourada e fumaça (20/12/2026)

- **Reflexo separado do nível** (`graphics_level.h`, `NFSMW_REFLECTION`, padrão 1). Na tabela do jogo os reflexos (carro e
  asfalto molhado) só existem no nível 3; o nível 2 muda o cenário distante e, pelo código, o retrovisor. O padrão passou a
  nível 1 com reflexo.
- **Lataria branca** (`car_paint.h`). Os carros são desenhados com a versão ps_1_1 do IDI_CAR_FX, a única que não
  multiplica o reflexo por 0,5. Com o reflexo ao vivo, pintura + reflexo passava de 1,0 e virava branco. Agora é metade em
  todas as versões, e menos ainda onde a pintura já está clara. `NFSMW_CAR_SHINE=1` volta à conta do jogo. Conferido em
  quadros vizinhos da mesma corrida, com a fórmula alternando.
- **FPS.** Duas corridas caíram na mesma pista (entre parênteses, os desenhos por quadro):

| Quadros | Nível 3 | Nível 1 com reflexo |
|---|---|---|
| 2281 a 2400 | 55,9 ms (1975) | 56,1 ms (1989) |
| 2401 a 2520 | 47,7 ms (1404) | 44,7 ms (1419) |
| 2521 a 2640 | 42,4 ms (1163) | 38,0 ms (1082) |

- **Fumaça dos pneus** (relato do usuário, confirmado). Ligando e desligando as partículas a cada 20 quadros na mesma
  corrida: 52 a 62 ms com fumaça e ~41 ms sem, quando ela cobre a tela. Fumaça leve ou distante: 1 a 5 ms. Trocar a
  consulta de sombra por um valor fixo ou cortar metade das camadas não deu ganho claro com fumaça leve. Dissolver as
  camadas perto da câmera foi testado, mas sem repetir a fumaça pesada: não provado, fora desta versão.
- O clock da GPU variou entre 600 e 900 MHz nessas corridas, mesmo com o controle em `performance`: parte da variação
  entre medições vem daí.

## 18. Fumaça reduzida, menu de ajustes e contador de FPS (20/12/2026)

- **Fumaça reduzida** (`particle_fade.h`, `NFSMW_SMOKE_LIGHT`, padrão 0). Todas as partículas do IDI_PARTICLES_FX somem a
  menos de 3 m da câmera e voltam inteiras a partir de 6 m. O ganho com fumaça pesada ainda não foi medido (item 17).
- **Menu** (`common/settings_menu.h`, Select + botão de cima). Contador de FPS e fumaça valem na hora; resolução, nível,
  reflexo, brilho, núcleo de vídeo e som valem ao reabrir. Cada mudança troca só a linha do ajuste no `graficos.cfg` (ou
  `nfsmw.cfg`), num arquivo novo que substitui o antigo. `NFSMW_SETTINGS_FILE` aponta outro arquivo (testes).
- **Contador de FPS**: o mesmo do Select + R3, agora também no menu e gravado no arquivo.

## 19. Saves, opções avançadas e o menu de vídeo do jogo (20/12/2026)

- **Saves**: o perfil fica em `gamedata/Documents/NFS Most Wanted`. Perfil e `graficos.cfg` voltaram idênticos após
  reiniciar o console. Todo arquivo aberto para escrita agora vai para o cartão ao ser fechado (`durable_file.h`, em outra
  thread).
- **Opções avançadas** (segunda página do menu, `kAdvancedOptions` em `graphics_level.h`): oito opções da tela avançada do
  jogo, com as faixas lidas do próprio jogo. Vazio = o que o nível define. As mudanças feitas no menu do jogo continuam
  valendo só até fechar.
- **Fora do menu**: anti-aliasing e over-bright (o jogo desliga), vsync (sempre ligado) e sombras. Com g_ShadowDetail 1 ou 2
  o jogo compara com uma textura de profundidade; o port cria texturas D24 como RGBA8, a leitura volta 0 e tudo fica na
  sombra. Na mesma corrida, ~13 FPS com sombras e ~22 sem (trechos diferentes da pista).
- **Travamento corrigido**: mudar "Resolution" no menu do jogo prendia o jogo num laço, porque nenhuma das seis resoluções
  dele estava na lista do port. O modo 640x480 passou a ser listado.

## 20. Queda no começo da carreira e vídeos lentos (20/12/2026)

- **Queda** (`ICALL unresolved 7cd07b70`, sempre no mesmo ponto, com ou sem `NFSMW_SOUND_PARALLEL`): os bancos `.abk`
  trazem código x86 próprio, executado por `dynamicThunk`. Ele lia o deslocamento de 8 bits de `mov [esi+d8],eax` e
  `mov eax,[esi+d8]` sem sinal; `[esi-0x2c]` virava `[esi+0xd4]` e estragava o som vizinho. Só 78 bancos usam
  deslocamento negativo (`CAR_TRANNY.abk`, `SWTN_*`). Os 386 programas dos bancos só usam instruções já tratadas. O
  autoteste de partida cobre o caso.
- **Vídeos** (VP6, 1024x512, 29,97 quadros/s, decodificados na thread de jogo): o tradutor fazia cada instrução MMX/SSE2
  faixa por faixa. Agora usa NEON (`recomp_simd.h`, `patches/pcrecomp/0018`), e a conversão de cor de cada linha
  (`sub_007F91BD`) é `movie_row.h`, com resultado idêntico. No vídeo de abertura da carreira, medido a cada 120 quadros:
  15 a 38 FPS antes (com mínimo de 7 na tela), 29 a 37 depois, com um trecho em 20.
- Teste: `tests/lift/check_simd_neon.sh` (arm64 no qemu) compara cada operação com a definição por faixa.
- Para aplicar em `gen/` é preciso traduzir de novo (`lift/run_lift.sh`).

## 21. Limite de 30 FPS, quatro núcleos e o custo do reflexo (21/12/2026)

Meta: 60 FPS em corrida não é alcançável (a GPU já passa de 85% nas cenas leves a ~55 FPS). 30 FPS travados quase.

- **Limite de FPS no menu do port** (`NFSMW_FPS`, sem limite ou 30), aplicado na hora (`setGuestFrameLimit`) e gravado
  em `nfsmw.cfg`.
- **Quatro núcleos por padrão** (`NFSMW_CORES`, antes 14 = núcleos 1 a 3, herdado de um aparelho RK3326). Em
  corridas do jogador com limite de 30, na mesma pista: espera por núcleo livre nas cenas de 1.200+ objetos 3,3 para
  1,6 ms por quadro.
- **Onde a thread do jogo gasta** (perf, corrida): 75% código do jogo traduzido, 19% camada D3D9 do port, 5% kernel.
  0,33 instrução por ciclo; 36% dos ciclos esperando instrução, 25% esperando dado. `-Os` não ajudou (mais faltas no
  cache de instruções); PGO já tinha ficado na margem de erro (seção 16).
- **O tempo da thread do jogo cresce com os objetos desenhados** (~20 µs cada): 10 ms com 500, 24 ms com 1.000,
  28 ms com 1.300.
- **Reflexo no carro** (`NFSMW_DRAW_COUNTS=1`, objetos desenhados fora da tela por quadro, corrida automática):

| Ajuste | Fora da tela |
|---|---|
| Reflexo desligado | 26 |
| Reflexo ligado, detalhe do reflexo no carro Baixo (padrão do nível) | 65 |
| Reflexo ligado, detalhe Alto | 200 |

- **Tela direta (kmsdrm) contra janela do sway (wayland)**, duas corridas automáticas de cada: cenas de 1.200+ objetos
  33 a 34 FPS contra 26 a 27. A janela dá a volta mais rápida ao menu do console, mas custa ~20%; o padrão continua kmsdrm.
- Corridas do jogador com limite de 30, quatro núcleos, mesma pista: trechos de 2 s em 30 FPS, 27% com o detalhe do
  reflexo no carro em Alto e 66% em Baixo.
  Sobram quedas para 28 a 29 nas cenas mais cheias.

## 22. Tradução mais enxuta e objetos distantes (22/12/2026)

Medido no RG52 Mini, uma volta do jogador em cada versão, mesma pista e carro, limite de 30 FPS, nível 1, 1280x720,
"Objetos distantes" em Original, clock em 2,0 GHz nas duas:

| | Anterior (`8ac3a38d`) | Nova (`e2ce4240`) |
|---|---|---|
| Thread do jogo, cenas de 1.100+ objetos (12 trechos cada) | 27,4 ms | 20,1 ms |
| Thread do jogo, 500 a 1.100 objetos (24 e 27 trechos) | 20,9 ms | 16,3 ms |
| Folga por quadro nas cenas de 1.100+ (`frame cap`) | 3,0 ms | 10,1 ms |
| Trechos de 4 s a 29,5 FPS ou mais | 78% de 36 | 100% de 39 |
| Pior trecho | 26,2 FPS | 29,6 FPS |
| RAM do jogo (pico de RSS) / vídeo | 783 / 229 MB | 774 / 229 MB |
| Queda da memória disponível do console | 660 MB | 657 MB |

- Falta uma sessão longa, com o aparelho quente. Nas cenas cheias, as threads `gl` (22 ms) e `render` (21 ms) agora custam
  tanto quanto a do jogo.
- **Cuidado ao ler o log:** o `game-thread CPU` da linha `[NFSMW PERF]` acompanha a thread `render`. O tempo do jogo está em
  `game thread: CPU` (`[NFSMW WAIT]`) e em `threads: game/`.

Tamanho do código traduzido, em instruções ARM:

| Código | Antes | Depois |
|---|---|---|
| Todas as funções traduzidas | 12,70 mi | 8,86 mi |
| 1.953 funções do perfil da corrida (77% da thread do jogo), média pesada pelo tempo | 1 | 0,57 |
| `sub_006E0200` (laço de desenho) | 3.708 | 2.796 |
| `sub_00729120` (objeto do cenário) | 2.286 | 1.083 |
| `sub_0045F490` (conta vetorial) | 518 | 117 |
| Executável | 58,1 MB | 42,4 MB |

Nenhuma das 200 funções mais quentes cresceu.

- **Pilha x87 em variáveis locais** (`lift/state_pass.py`, `NFS_ENTER`/`NFS_DEPTH`/`NFS_CALL` em `arm64_guest.h`): a
  análise prova a profundidade da pilha em cada bloco e chamada de 39.269 das 40.082 funções, e o compilador passa a usar
  registradores. As demais seguem na pilha em memória. Função que sai com profundidades diferentes (o `exp` da
  biblioteca C, `sub_007CF3AE`) nunca é adivinhada: quem a chama também fica na pilha em memória.
- **Flags do x86** só atravessam chamadas e retornos onde alguém as lê (112 funções as recebem, 10 as devolvem).
- **Sem busca em tabela:** `_ftol2` embutida em cada uso, caixa contra a câmera (`hot_math.h`) e matrizes do D3DX em C.
- **Objetos distantes** (`NFSMW_DISTANT`, menu do port, na hora): multiplica por 1,5 ou 2 o tamanho mínimo na tela que o jogo
  já exige de um objeto do cenário (`config/scaled.txt`). Padrão: original.
- **Diferença conhecida:** `_ftol2` fora da faixa agora devolve o valor indefinido do x87 (como no PC); antes saturava.
- Testes: `tests/lift/check_state_pass.sh` compara cerca de 2.150 funções com a tradução sem a análise, a partir de estados
  aleatórios (registradores, pilha e memória; dois NaN contam como iguais). Só entram funções sem chamada indireta nem
  importada. Compilar com `-DNFS_LW_CHECK=ON` confere cada chamada com o jogo rodando (`[X87]` no log).

## 23. Engasgos do carregamento e o custo da perseguição (22/12/2026)

- **Causa:** `ReadFile` lia o cartão segurando a trava do jogo. Na carreira, a cidade, os carros e as falas da polícia
  carregam enquanto o jogador dirige, e a thread do jogo esperava 15 a 60 ms. Agora as threads de carregamento leem sem a
  trava (`runtime/common/unlocked_read.h`).
- **Resultado** (sessões do jogador na carreira, nível 1, 1280x720): engasgos com 15 ms ou mais dessa espera, 23 em 5,4 min
  antes e 0 em 17,1 min depois. Os engasgos por minuto, de qualquer causa, foram de 6,9 para 5,3 (a segunda sessão foi bem
  mais pesada).
- **30 FPS não se mantêm em perseguição com chuva:** 53% dos trechos de 4 s a 29,5 FPS ou mais, pior trecho 19,5. A thread do
  jogo gasta 28 a 36 ms por quadro, às vezes com só 750 a 900 objetos: ali o custo não é o desenho.
- Nesses trechos a thread de som sobe de ~3 para 5 a 7 ms por quadro, e a espera `events/threads` do jogo sobe junto, de ~2
  para 4 a 6 ms. Falta provar se uma causa a outra.
- **Calor:** até 85 °C; o clock oscila entre 1,4 e 2,0 GHz (média 1,84). As quedas começaram antes, ainda a 2,0 GHz.
- `/proc/self/io` não existe no kernel do console: o antigo contador `process reads` marcava sempre 0. O novo é
  `loader threads read`.
- RAM: pico de 795 MB, estável em 19 minutos.

## 24. O som na perseguição (22/12/2026)

- **Perfil de uma perseguição** (`perf` a 397 Hz; o gravador derrubou o jogo para 11 a 20 FPS, então só valem as proporções):
  thread do jogo 19,8 ms por quadro sem polícia e 36,7 com polícia, espalhados em centenas de funções de física e IA; thread
  de som 3,2 e 9,5 ms, concentrados em poucas.
- **Feito:** mistura, mudança de tom e decodificação ADPCM em C/NEON (`runtime/common/audio_math.h`), com amostras iguais bit a
  bit às do original (`check_state_pass.sh`). No RG52 Mini: 874 → 291 ns, 3208 → 1458 ns e 5833 → 2041 ns por chamada. As
  cadeias geradas do mixer são lidas direto da memória, sem o decodificador byte a byte (ganho não medido em separado).
- **Corrigido:** os shims eram compilados sem `-ffp-contract=off`, então as funções nativas podiam arredondar diferente do teste.

| Sessões na carreira | Antes (17 min) | Depois (9 min) |
|---|---|---|
| Trechos de 4 s a 29,5 FPS ou mais | 53% | 88% |
| Idem, só os 5 primeiros minutos, ambos a 2,0 GHz | 69% | 83% |
| Pior trecho | 19,5 | 25,0 |
| Engasgos por minuto | 5,3 | 3,0 |
| Thread de som, 1200 a 1500 desenhos | 4,2 ms | 2,9 ms |
| Espera `events/threads` do jogo, idem | 3,4 ms | 2,3 ms |

- **Ressalva:** não é a mesma perseguição. A segunda sessão começou fria (39 °C contra uma sequência de testes), ficou sempre a
  2,0 GHz e teve cenas mais leves. A comparação dos 5 primeiros minutos é a mais justa, mas também não é idêntica.

## 25. Acesso à memória do jogo em uma instrução (22/12/2026)

- **Causa:** na perseguição o custo se espalha por cerca de 1900 funções traduzidas; nenhuma sozinha compensa reescrever. Em
  comum, cada endereço era calculado em 32 bits e só depois somado à base: um `add` a mais por acesso (14,7% das amostras do
  código traduzido). No console, a thread do jogo gasta cerca de 0,9 dos 3,0 ciclos por instrução esperando instruções
  (`ic_dep_stall`) e outro tanto esperando dados; a iTLB pesa só 0,06.
- **Feito:** `direct_addresses()` em `lift/state_pass.py` escreve base + registrador + deslocamento, e o esp fica guardado como
  endereço real (`NFS_HOST_SP`, `runtime/guest/arm64_guest.h`). Deslocamentos de 64 KB ou mais continuam em 32 bits, porque o
  índice pode ser negativo. As duas formas só diferem se um ponteiro a menos de 64 KB de 0 ou de 4 GB cruzar essa ponta; o
  runtime reserva 64 KB além das duas pontas para que isso continue sendo falha de acesso.
- **Teste:** `check_state_pass.sh`, 2157 funções e cerca de 23600 execuções contra a tradução original, nenhuma diferente.
  Outras 2800 execuções desistiram e 115 funções nunca terminaram: essas não têm comparação completa. No teste, os 64 KB de cada
  ponta são mapeados também do outro lado, porque estados aleatórios põem ponteiros ali; sem isso, 29 execuções paravam em
  só uma das formas. Demais testes do PC passaram, quadros iguais aos de referência. Código: 40,0 → 37,7 MB.

Console, corrida automática (`NFSMW_KEY_SCRIPT`, pasta de saves vazia), duas corridas por versão, CPU da thread do jogo:

| Desenhos por quadro | Antes | Depois |
|---|---|---|
| 300 a 600 | 13,8 ms | 13,3 ms |
| 600 a 900 | 17,5 ms | 16,4 ms |
| 900 a 1200 | 18,7 ms | 17,3 ms |

- **Corrigido depois (seção 26):** com quatro corridas da versão nova em vez de duas, o ganho cai para cerca de 3% e fica dentro da
  variação do teste.
- **Ressalva:** cerca de 6 a 7% acima de 600 desenhos, valor aproximado: as corridas não são idênticas e duas da mesma versão
  diferem em até 0,8 ms. Uma terceira corrida da versão anterior ficou de fora porque a cena parou em 1161 desenhos. Não houve
  polícia nessas corridas.

Sessão na carreira com perseguição (7,7 min), contra a da seção 24 (8,9 min):

| | Seção 24 | Esta |
|---|---|---|
| Trechos de 4 s a 29,5 FPS ou mais | 88% | 62% |
| Trechos a 28 FPS ou mais | 95% | 91% |
| Pior trecho | 25,0 | 23,3 |
| Engasgos por minuto | 3,0 | 4,2 |
| Desenhos por quadro, som por quadro | 948, 2,7 ms | 1010, 3,1 ms |
| Temperatura média, menor clock | 71 °C, 2016 MHz | 79 °C, 1416 MHz |

- **Ganho não confirmado na perseguição.** A sessão foi mais pesada e mais quente (começou a 57 °C, logo depois das corridas
  automáticas; a outra a 41 °C). Descontando desenhos e som (usado como medida indireta da quantidade de carros) e só com o clock
  cheio, a versão nova dá -0,2 ms por quadro, com incerteza de 0,5: não se distingue de zero. Alguns grupos de trechos
  parecidos melhoraram (-1 a -2 ms) e outros pioraram (+1 a +2 ms).
- O jogador não notou nada de errado na imagem, nos carros ou na polícia; o jogo fechou normalmente. RAM: pico de 806 MB.

## 26. Chamadas gravam só o que mudou, e um teste que repete o mesmo trabalho (22/12/2026)

- **Causa:** antes de cada chamada, retorno e volta de laço, os 8 registradores do jogo eram gravados em `g_cpu`, mesmo os que não
  tinham mudado: uma leitura e uma gravação à toa por registrador. E cada função gastava 4 instruções, uma delas uma leitura,
  para achar o `g_cpu` da thread.
- **Feito:** `dirty_registers()` em `lift/state_pass.py` acompanha, por todos os caminhos, o que foi alterado desde a última troca, e as
  macros gravam só isso; forma desconhecida grava todos. `-ftls-model=local-exec` em `nfs_guest`. Código: 37,7 → 34,8 MB.
- **Teste:** `check_state_pass.sh` sem diferença; a compilação com `NFS_LW_CHECK` confere em cada troca que o registrador deixado de
  fora já estava em `g_cpu` (com um erro proposital na regra, acusa centenas de casos). Demais testes do PC passaram.
- **Corrida automática não serve para ganhos pequenos:** duas corridas da mesma versão diferem em até 2,2 ms por quadro
  (trânsito e trajeto mudam). `tests/lift/bench_versions.sh` compila as funções do teste em cada versão e as cronometra a partir
  dos mesmos estados; a soma de verificação mostra que fizeram o mesmo trabalho.

RG52 Mini, 2,0 GHz, 3392 casos, 4 passadas intercaladas:

| Versão | Tempo | Pesado pelo perfil da perseguição |
|---|---|---|
| Seção 24 (som) | 3,1 ms | referência |
| Seção 25 (acesso em uma instrução) | -4,1% | -0,3% |
| Seção 26 (esta) | -10,7% | -7,8% |

- **Ressalva:** o teste só alcança funções sem chamada indireta nem importação: 268 das que aparecem na perseguição, 9% das
  amostras do código traduzido. O efeito no jogo inteiro ainda depende de uma sessão real.
- **Cuidado:** a primeira versão desse teste deixava funções gravarem pelos 4 GB do jogo, esgotou a RAM do console e o deixou sem
  responder por alguns minutos. Agora só a imagem, a arena e a pilha existem (55 MB).

Sessão real na carreira com perseguição (5,3 min, começou a 47 °C):

| | Seção 24 | Seção 25 | Esta |
|---|---|---|---|
| Trechos de 4 s a 29,5 FPS ou mais | 88% | 62% | 81% |
| Trechos a 28 FPS ou mais | 95% | 91% | 97% |
| Pior trecho | 25,0 | 23,3 | 26,4 |
| Só trechos com mais som (4 ms ou mais): trechos, FPS médio | 4, 27,0 | 14, 27,0 | 5, 28,3 |
| Desenhos e som por quadro | 948, 2,7 ms | 1010, 3,1 ms | 939, 2,8 ms |
| RAM, pico | 786 MB | 806 MB | 777 MB |

- **Ganho na partida:** descontando desenhos e som, com clock cheio, a thread do jogo gasta 1,3 ms a menos por quadro que na seção 24
  (incerteza 0,5) e 1,1 a menos que na 25 (incerteza 0,5): cerca de 5 a 6%.
- **Ressalva:** sessões curtas e diferentes; os trechos mais pesados são poucos (5), e neles o jogo ainda fica em 26 a 29 FPS.
- A parada de 1,6 s é o envio das texturas ao carregar a pista; aparece igual nas três sessões (1,6, 1,4 e 1,6 s).

## 27. Trancos com o contador em 30 FPS (24/12/2026)

Relato: o contador marca 30, mas o jogo parece engasgar. Sessão de 23/12, cenas com mais de 700 desenhos (~7 min): 84% dos trechos
de 4 s a 29,5 FPS ou mais, e 49 quadros de 53 a 135 ms, um a cada 9 s.

- **Medição do próprio port (resolvido):** a linha de memória do log lia `/proc/self/smaps_rollup` a cada 120 quadros, na thread de
  vídeo. O kernel percorre a memória inteira do jogo para responder: 12 a 49 ms (`perf` da perseguição, seção 23). 8 dos 49 quadros
  lentos caem exatamente nesse quadro, e são os 8 sem outra explicação. A leitura saiu; só some do log o número de `huge pages`.
- **Reserva de memória do jogo (resolvido):** `GuestHeaps::alloc` percorria todos os espaços livres até achar um que coubesse. Na mesma
  gravação, tomou ~1,5 s seguidos em um carregamento e pausas curtas na corrida. `guest/free_ranges.h` acha o mesmo espaço sem
  percorrer; `test_free_ranges` compara os endereços com os da busca antiga em 60 mil operações.
- **Ritmo (`NFSMW_PACE`, ligado):** o limite seguia só o relógio, e um quadro podia ficar 1, 2 ou 3 atualizações na tela com a mesma
  média de 30. Agora a thread que mostra o quadro espera a atualização certa, pelo contador da tela (DRM). O log conta quanto tempo os
  quadros ficaram: `[NFSMW PACE]`, também com a opção desligada, para comparar.
- **FSR 1 (`NFSMW_FSR`, desligado):** só a etapa de ampliação (EASU), sem a de nitidez. Onde os pixels vizinhos são quase iguais usa o
  filtro simples, mais barato. `tests/fsr1_check.cpp`, recorte de uma corrida de 960x540 para 1280x720, erro contra a imagem nativa:
  simples 2,52, FSR 1,87. Custo no console: seção 28, não compensa.
- **Procura de arquivos (resolvido no código, ganho não medido à parte):** abrir um arquivo pela primeira vez listava cada pasta do
  caminho no cartão. `common/path_index.h` lê as pastas uma vez, em outra thread, na abertura.
- **Desfoque de movimento (`NFSMW_MOTION_BLUR`, desligado):** o do próprio jogo (`g_MotionBlurEnable`). O jogo o descartava em silêncio
  porque a placa não declarava `D3DPBLENDCAPS_BLENDFACTOR`; agora declara, só com a opção ligada. Age acima de ~90 km/h da câmera.
- **Em aberto:** os outros 41 quadros lentos, quase todos com criação de texturas. A decodificação e o envio somam poucos
  milissegundos, então a causa é outra. `NFSMW_PROFILE=hitch` grava o que cada thread fazia só nos quadros lentos, e
  `tests/hitch_report.py` compara com quadros normais.

## 28. A cena de abertura da carreira como régua (24/12/2026)

`NFSMW_BENCH=1` abre o jogo direto na cena do evento 16.1.0 (`SkipFE`, opção do estúdio que ficou no `speed.exe`) e grava cada quadro.
Ninguém dirige: três rodadas iguais deram 44,0, 45,0 e 43,6 FPS. `tests/bench_scene.sh` roda no console, `tests/bench_compare.py` compara.
960x540, nível 2, sem limite de FPS; a 1.1 foi compilada com o mesmo gancho.

| | FPS | 1% piores |
|---|---|---|
| 1.1 (2 rodadas) | 43,9 / 42,9 | 44 / 48 ms |
| Nova (5 rodadas) | 42,6 a 45,0 | 44 a 46 ms |
| 854x480 | 46,3 | 41 ms |
| 960x540 com FSR 1 | 34,6 | 48 ms |
| 854x480 com FSR 1 | 36,9 | 46 ms |
| Desfoque de movimento (2 rodadas) | cerca de 10% menos quadros | |

- **Velocidade:** a nova é igual à 1.1.
- **Tranco a cada 120 quadros:** na 1.1, ~18 ms além do normal em todos os ciclos das duas rodadas; na nova, nenhum em cinco.
- **Ritmo, com limite de 30:** quadros com exatas 2 atualizações na tela: 80 a 85% sem `NFSMW_PACE`, 91 a 99% com ele (fora o
  primeiro grupo, que pega o carregamento).
- **FSR 1:** o filtro custa mais do que a resolução menor economiza.

Clock, com limite de 30 e o console já quente (duas rodadas cada):

| | FPS | quadros > 45 ms | na tela na hora certa | temperatura média |
|---|---|---|---|---|
| Tudo no máximo (atual) | 29,2 / 29,5 | 41 / 35 | 94 / 96% | 85,7 / 84,8 °C |
| CPU sob demanda (`schedutil`) | 29,5 / 29,5 | 40 / 33 | 96 / 97% | 84,2 / 83,4 °C |
| CPU até 1608 MHz | 29,5 / 29,4 | 26 / 33 | 96 / 96% | 83,6 / 83,3 °C |
| GPU sob demanda | 28,6 / 28,8 | 89 / 74 | 90 / 92% | 85,0 / 85,1 °C |

O teto de 1608 MHz não perde nada e esquenta ~2 °C menos, mas também não melhora os trechos pesados: neles quem limita não é o clock
da CPU. No mais lento em relação aos desenhos (40 a 45 s da cena, ~520 desenhos), a GPU chega a 97%. A GPU sob demanda piora.
Consumo de bateria não medido. O padrão não mudou.

## 29. Menos trabalho na tradução dos comandos (24/12/2026)

Sem limite de FPS quem segura a cena é a thread que fala com o driver (83% do tempo dela é dentro da libmali) ou a GPU. Três cortes, sem
mudar o que é desenhado:

- **Buffer das partículas (`common/discard_ring.h`):** o jogo reescreve ~26 vezes por quadro o começo de um buffer de 98 KB, uns 500 a
  800 bytes por vez, dizendo que o resto pode ser jogado fora. O driver copiava os 98 KB em cada uma (126 us). Agora cada versão vai
  para bytes ainda não usados do mesmo buffer (2 us). `NFSMW_DISCARD_RING=0` volta ao modo antigo.
- **Constantes dos shaders:** cada efeito enviava o conjunto inteiro (7,5 KB). Agora vão só as que o shader em uso lê
  (`floatRegistersRead`). Era 13 de cada 16 GB copiados pela thread de desenho na cena.
- **Contador de FPS e menu do port:** perguntavam ao driver, todo quadro, o endereço de uma variável, e a resposta só vinha depois da
  fila toda. Agora perguntam uma vez.

Mesma cena, ordem A B B A, 960x540, sem limite:

| | FPS | 5% piores | 1% piores | CPU por quadro |
|---|---|---|---|---|
| Antes (2 rodadas) | 47,3 / 44,6 | 34 / 38 ms | 40 / 45 ms | 12,4 / 13,2 ms |
| Depois (2 rodadas) | 50,8 / 50,8 | 30 / 30 ms | 35 / 36 ms | 10,5 / 10,8 ms |

O que sobra nessa thread: desenhar em si (54%), trocar de alvo de desenho (12%) e enviar texturas (5%).

## 30. Cores e iluminação (24/12/2026)

O tom quente e as luzes estouradas vêm da última passada do jogo sobre a imagem 3D (`IDI_VISUALTREATMENT_FX`, shader ps_2_0): ela tira
metade da cor (c6 = 0,5) e, onde há claridade, soma a cena de novo 1,75 vez (c2) num amarelo com metade do azul (c5 = 0,88 0,80 0,44).

`common/picture_look.h` reescreve esse shader, e só ele (`FxResource.PictureLookEntersOnlyTheVisualTreatment`): muda essas três
constantes por um fator, tira o amarelo do que é quase cinza (asfalto, concreto, céu), curva os claros em vez de cortar e aplica
contraste, saturação, temperatura e brilho. Não há passada a mais, e velocímetro e menus são desenhados depois. Com tudo em "Original"
os cálculos são os do jogo. `NFSMW_LOOK_SPLIT=0.5` mostra a imagem do jogo na metade esquerda, para comparar.

O shader ps_1_1 da mesma passada ("Tratamento de cor: Baixo", nas opções avançadas) não é alterado: com ele a paleta não age.

Custo na mesma cena, original contra moderna:

| | Original | Moderna |
|---|---|---|
| 960x540, nível 2, sem limite (2 rodadas cada) | 50,2 / 49,6 FPS | 49,8 / 49,2 FPS |
| 1280x720, nível 1, sem limite (3 e 4 rodadas) | 43,7 / 43,2 / 43,3 | 43,7 / 41,1 / 41,4 / 40,5 |
| Padrão do pacote: 1280x720, nível 1, limite de 30 (1 e 2 rodadas, média da cena inteira) | 28,5 | 28,1 / 27,8 |

Em 1280x720 são uns 4% sem limite, porque a conta é feita por pixel. A linha de 960x540 é de antes de enxugar o shader.

Pixels estourados (acima de 97% de brilho) em seis quadros: até 40% no original, 0% na moderna.

## 31. Buraco na sombra embaixo do carro (24/12/2026)

- **O que se via:** com um lado do carro na calçada, um pedaço da sombra sumia, com borda reta (fotos do usuário no console).
- **Causa (do jogo original):** `sub_00743EA0` põe uma malha de 4x4 pontos no chão, 2 cm acima da altura achada em cada ponto. Entre um ponto
  no asfalto e outro na calçada a linha reta passa por baixo da calçada, que esconde esse trecho.
- **Correção:** `runtime/common/car_shadow.h`, chamada em `0x0074443C`, com as 16 alturas prontas. Cada ponto sobe até o maior degrau vizinho,
  medido contra a inclinação da rua (até 40 cm; acima disso é parede). Nenhum ponto a mais e nenhum desenho a mais.
- **Limite:** perto do meio-fio a sombra flutua sobre o asfalto até a altura do degrau. Em rua plana ou ladeira ela é a do jogo; em rua abaulada sobe poucos cm (4 no exemplo da carreira).
- **Opção:** `NFSMW_CAR_SHADOW` (1 padrão, 0 original), no menu em "Cores e iluminação", na hora.
- **Teste:** `tests/runtime/test_car_shadow.cpp`: calçadas de 8 a 25 cm em várias posições, ângulos e ladeiras; nenhuma parte sob o chão.
- **Tom:** `NFSMW_CAR_SHADOW_TONE` (0 original, 1 a 3 = 75%, 55% e 35% da força). Muda em `0x0074449F` a força (alfa) que o jogo já calculou; nenhum desenho a mais.

## 32. Carro escuro com o reflexo desligado (24/12/2026)

- **O que se via:** com "Reflexo no carro e no chão" desligado, o carro ficava muito mais escuro que a rua.
- **Causa (do jogo original):** a pintura sempre soma o que o carro reflete, um cubo de seis imagens. Com `g_CarEnvironmentMapEnable` em 0
  o jogo limpa as seis de preto uma vez (`0x6DE85D`) e nunca mais desenha nelas: a lataria perde a luz do ambiente.
- **Correção:** `runtime/common/car_unlit.h`, chamada em `0x006BD446`: a mesma limpeza, com cinza 107 (de 255) em vez de preto.
- **O valor** vem de quadros da cena da carreira, comparando a pintura vermelha com reflexo, com preto e com um cinza de teste (140).
- **Limite:** a luz é fixa. Na sombra o carro fica um pouco mais claro do que com o reflexo ao vivo; em sol forte, um pouco mais escuro.
- **Custo:** nenhum medido: 1370 quadros (preto) e 1379 (cinza de teste) nos 48,4 s da cena; com reflexo, 1362.
- **Opção:** `NFSMW_REFLECTION`: 0 desligado (corrigido), 1 ligado (padrão), 2 desligado como no jogo original. Vale ao reabrir o jogo.

## 33. O ritmo com a tela perdia quadros (24/12/2026)

- **O que se via:** em 1280x720 a corrida ficava em 26 a 29 FPS, contra 29,5 a 29,9 na 1.1, com a GPU e a CPU menos ocupadas.
- **Causa:** `NFSMW_PACE` (seção 27). O quadro pronto esperava ~27 ms pela atualização certa, mas a cópia para a tela só terminava dentro
  da troca, atrás do desenho do quadro seguinte. Quando passava da atualização, o quadro ficava 3 em vez de 2 e o tempo não voltava.
- **Correção:** a cópia termina durante a espera (fence, `d3d9_gles.cpp`), e um quadro perdido é recuperado no seguinte se já houver
  outro pronto na fila (`present_pacer.h`, no máximo 2 atualizações, para não virar rajada).

Cena da carreira, 1280x720, nível 1, sem reflexo, limite de 30, duas rodadas cada:

| | FPS | 95% dos quadros até | 99% até |
|---|---|---|---|
| Ritmo antigo | 28,2 / 28,2 | 47 / 46 ms | 68 / 67 ms |
| Livre | 29,2 / 29,2 | 42 / 43 ms | 78 / 80 ms |
| Ritmo corrigido | 29,5 / 29,4 | 41 / 42 ms | 92 / 96 ms |

Fora dos trechos de carregamento, 297 a 299 de cada 300 quadros ficam exatas 2 atualizações na tela (antes, 240 a 283).
O 1% pior ficou mais alto: são os trancos das trocas de cena, que antes ficavam diluídos nos quadros atrasados ao redor.
Em corridas do jogador, o desfoque de movimento desligado levou a média de 25,8 para 28,9 FPS (corridas diferentes, ritmo antigo).

## 34. Sombra que falha em ladeira e rua inclinada (24/12/2026)

- **O que se via:** em alta velocidade, em rua inclinada para o lado, subida ou descida, a sombra do carro falhava por um instante.
- **Causa provada (do jogo original):** quando a busca não acha chão em um dos 16 pontos, `sub_00743EA0` usa a altura do chão no meio do carro.
  No plano é a mesma; em ladeira o ponto entra na rua ou fica no ar. Medido na cena da carreira: um canto 13 cm fora do lugar e, no carro
  principal, um quadro sem nenhum ponto, com pontas até 19 cm fora.
- **Correção:** `car_shadow_fill` (`car_shadow.h`). O ponto vai para o plano dos outros, medido contra a inclinação do carro; sem nenhum ponto vale a última
  distância entre carro e chão, por até 20 quadros. Pontos com chão não mudam.
- **Descartado na cena:** a rua desenhada estar acima da calculada. A parte escondida da sombra, pintada de vermelho, só apareceu sobre objetos à frente dela.
- **Limite:** a cena tem pouca ladeira e o carro não salta. O log diz quantas sombras foram corrigidas (`[SHADOW]`), para conferir em corrida.

### 34.1 Faixa da sombra enterrada (foto do usuário, 24/12/2026)

- A correção acima não resolveu a falha vista na corrida: com o carro inclinado sumia uma faixa da malha, com borda reta. Só 352 de 29.400 sombras
  tinham ponto sem chão. Hipótese: ali a busca acha um chão mais baixo que o asfalto desenhado. Não foi medido no local da foto.
- **Ponto mais de 20 cm abaixo do plano dos outros** volta para o plano (`kShadowSunk`).
- **Folga de profundidade:** o jogo desenha a sombra sem nenhuma. Agora cada ponto anda em direção à câmera, sem sair do lugar na imagem, como se estivesse
  15 cm acima da rua (`car_shadow_pull`, `kShadowPull`), medido contra a inclinação da própria sombra. O desenho é reconhecido pela cor 0x818081.
- **Prova:** com duas colunas da malha enterradas 12 cm de propósito, a parte escondida some do asfalto na maioria das imagens da cena; em
  algumas, com a câmera baixa ou de longe, ainda sobra um pedaço.
- **Custo:** nenhum medido (29,5 FPS). A sombra escurecia até 15 cm da base do carro à frente dela: corrigido em 34.2.
- O `[SHADOW]` do log conta também os pontos abaixo da rua.
- **Aprovado pelo usuário** em corrida, no ponto da falha (24/12/2026): 30,2 FPS, pior trecho 29,8, sem erros. Só 8 de 22.200 sombras tinham ponto a mais
  de 20 cm abaixo dos outros (até 25 cm), então quem resolveu foi, ao que tudo indica, a folga de profundidade.

### 34.2 Sombra por cima do carro na garagem (print do usuário, 24/12/2026)

- **O que se via:** corte reto e escuro na parte de baixo das rodas, da saia e do para-choque. Vinha da folga de 34.1, com a câmera baixa.
- **Correção:** os sombreadores do efeito do carro (`IDI_CAR_FX`) marcam no estêncil (bit 0x80) os pixels que pintam com profundidade, e a sombra
  não entra neles (`car_stencil`). A folga continua no asfalto. As marcas saem quando o jogo limpa a profundidade.
- **Prova:** mesmo menu e ângulo do print, antes com o corte e depois limpo.
- **Custo:** nenhum medido. Cena de benchmark sem limite, duas passagens de cada: 40,3 e 39,0 FPS antes; 39,3 e 39,8 agora.

### 34.3 Sombra cortada no chão do esconderijo (print do usuário, 24/12/2026)

- **O que se via:** atrás do carro, no esconderijo da carreira, a sombra terminava num arco nítido. Defeito criado pela correção 34.2.
- **Causa (desenhos de um quadro, `NFSMW_TRACE_FRAME`):** ali o jogo pinta o carro espelhado sob o piso, depois o cenário, depois o carro. As marcas
  do espelhado ficavam no chão e a sombra não entrava nelas. Na rua a ordem é mundo, carros, sombras.
- **Correção:** `CarMarks` (`car_shadow.h`): marcas feitas antes do cenário são apagadas quando o carro começa a ser pintado.
- **Prova:** mesma tela no console, antes com o arco e depois com a sombra inteira; rodas e saia continuam limpas.
- **Custo:** nada muda no quadro da rua que foi registrado (nenhuma marca antes do mundo); o FPS não foi medido de novo.

### 34.4 Lataria escura embaixo com o reflexo ligado (print do usuário, 24/12/2026): é do jogo

- Para-choque azul-escuro no esconderijo: média 7, 7, 12 (de 255) com as cores do port e 8, 8, 9 com as originais.
- A pintura não tem luz ambiente: cada uma das três luzes chega com 10% na face virada para longe dela, multiplicada pelo sombreado de fábrica da peça.
  O reflexo quase some na face virada para a câmera. Nada foi alterado.

## 35. Menu enxuto e ajustes por console (24/12/2026)

- **Menu:** de 31 para 22 opções. Só no arquivo: ritmo, FSR, vídeo em núcleo separado, som em paralelo, desfoque, tratamento de cor e os dois
  ajustes finos do reflexo no carro. As duas opções da sombra viraram uma (`NFSMW_CAR_SHADOW_TONE`, com `original`).
  Fumaça, objetos distantes e reflexo no carro ficam em "Opções avançadas de vídeo": 6 opções na página principal, 8 em cada uma das outras.
- **Padrões:** os ajustes que o usuário usa no RG52 Mini (nível 2 com reflexo, objetos distantes no mínimo, luzes mais suaves, temperatura 2).
- **Console reconhecido pelo lançador** (`NFSMW.sh`): processador em `/proc/device-tree/compatible`, tela em `/sys/class/drm` (a embutida antes
  da TV) ou `fb0/modes`. O nome fica em `NFSMW_DEVICE`. Perfil completo para o RK3562 e os mais fortes; leve para o RK3326 e os desconhecidos.
- **Arquivo da 1.1, sem `NFSMW_DEVICE`:** fica como está, menos em console fraco ainda em 1280x720, que recebe o perfil leve; o antigo vai para
  `nfsmw-antes.cfg`.
- **O perfil leve não foi medido em um R36S.** Os testes usam consoles de mentira (`tests/launcher_test.sh`).

## 36. Luz nas áreas escuras, um HDR simulado (24/12/2026)

- **O que se via (print do usuário):** com o tempo fechado, o carro quase preto e um escurecido borrado em volta dele.
- **Causa do escurecido em volta (do jogo):** a última passada mede o brilho numa cópia **borrada** da cena (320x180) e multiplica a imagem
  por um valor da curva: perto de 0,1 onde a vizinhança é escura, 1,0 mais o clarão onde é clara. O carro escuro puxava o chão junto.
- **Causa do carro preto (do jogo):** cada uma das três luzes chega com 10% na face virada para longe dela, e não há outra luz (34.4).
- **Correção, fixa em todos os consoles e sem passada a mais.** Foi uma opção de menu (original, suave, forte); o usuário aprovou o forte e
  pediu para tirar a escolha, então os valores estão nos próprios shaders:
  - em volta (`picture_look.h`): pixel mais claro que a vizinhança usa o próprio brilho na curva;
  - partes escuras: ganham luz em proporção ao que têm até 35% de brilho, e o preto continua preto;
  - carro (`car_light.h`): uma parte de cada luz (30% a mais), na cor dela, chega a todas as faces. O lado iluminado não muda.
- **Medido no console**, saída do esconderijo, original / suave / forte: para-choque azul 8,9,18 / 12,15,29 / 16,22,43.
- **Custo:** cena de benchmark sem limite, duas passagens: original 41,1 e 39,2 FPS, forte 40,0 e 39,1. Dentro da variação.
- **Não medido** em console mais fraco (R36S).
- **Limite:** com `NFSMW_VISUAL_TREATMENT=0` só a luz do carro age.

## 37. Suavização de serrilhado e vinis redesenhados (24/12/2026)

### 37.1 Suavização de serrilhado (`NFSMW_ANTIALIAS`, no menu, muda na hora)

- A do próprio jogo (`g_FSAALevel`) não tem efeito no port. A do port é por hardware: a cena é desenhada com 2 ou 4 amostras por ponto, que a
  GPU guarda na memória interna e junta sozinha (`GL_EXT_multisampled_render_to_texture`). A última passada e o painel não a usam.
- **Limite:** suaviza contornos de objetos. Folhas e grades recortadas por textura continuam como eram.
- **Custo no RG52 Mini**, cena de benchmark sem limite: desligada 42,3, 2x 40,0, 4x 39,4 FPS. Em outra série, já com os vinis: 39,1 sem e
  37,7 com 4x. O console frio faz mais quadros (a cena sem nada deu 42,3 e 39,7), então a diferença exata é incerta: de 1 a 3 FPS.
  Com o limite de 30: 29,4 FPS sem nada e 29,0 com 4x e os vinis novos.
- **Trocar com o jogo rodando:** mais de 160 trocas seguidas no console, sem erro.
- **Partida do usuário (24/12, 10 minutos):** passou para 2x aos 3 minutos. Em 2x, com perseguição e chuva: média 29,7 FPS, quedas a 25-28
  com a GPU em 93-99%. O 4x só rodou em cenas leves (30,2), então não há comparação direta em perseguição.
- **Padrão:** 2x no perfil completo (escolha do usuário; 4x fica no menu), desligada no leve (2x custou 0,5 FPS com o perfil leve, mas medido no RG52 Mini, não em um R36S).

### 37.2 Vinis (`NFSMW_SHARP_VINYLS`, só no arquivo)

- **Não há níveis de qualidade no jogo.** Cada vinil dos `VINYLS.BIN` é uma imagem única de 512x512 com 256 cores. O jogo junta cor, vinil e
  faixas do carro em uma textura de 512x512, sem versões menores: uma lateral ocupa uns 260x60 pontos dela.
- **O que o port faz** (`vinyl_remaster.h`): redesenha essa textura pronta na GPU, em 2048x2048 (1024x1024 em imagem de até 480 linhas e do quinto
  carro em diante). Segue a direção das bordas, alisa os degraus ao longo delas e firma a passagem de uma cor para a outra. Vale para qualquer
  vinil e carro, e os arquivos do jogo não mudam. Também cria as versões menores que faltavam, para não tremer de longe.
- Feito em 18 quadros, uma faixa por quadro; até terminar o carro usa a pintura do jogo. Uma pintura nova refaz o trabalho.
- **Custo**, cena de benchmark sem limite: perfil leve com o console já quente, três passagens de cada, 54,1 FPS sem e 53,6 com;
  perfil completo, uma de cada, 39,7 sem e 39,1 com. O usuário pediu para não usar no perfil leve se passasse de 1 FPS. Medido no
  RG52 Mini com os ajustes do perfil leve, não em um R36S.
- **Memória:** 21 MB por carro em 2048x2048, 5 MB em 1024x1024. Liberada 600 quadros depois de o carro sumir.
- **Limite:** os desenhos ficam nítidos, mas não ganham detalhe que a arte original não tem; cantos muito agudos ficam um pouco arredondados.

## 38. Quanto falta para 60 FPS (26/12/2026)

Cena de benchmark sem limite de FPS, programa da 1.2 no RG52 Mini. A tela para em 60,5 Hz.

| Ajuste | FPS | 5% piores | Pior trecho de 5 s |
|---|---|---|---|
| 1280x720, nível 2, reflexo, 2x (2 rodadas) | 42,0 / 41,9 | 36 ms | 29 |
| 960x540, nível 2, reflexo, sem suavização | 53,5 | 28 ms | 42 |
| 960x540, nível 1, sem reflexo, sem suavização | 54,3 | 30 ms | 40 |
| 854x480, nível 1, sem reflexo, sem suavização | 56,1 | 26 ms | 45 |
| 426x240, nível 2, reflexo, sem suavização (2 rodadas): vídeo quase sem carga | 58,4 / 58,5 | 22 ms | 54 |

- **Nesta cena quem segura é o chip de vídeo.** Sem ele, o processador entrega quase 60; só acima de 800 desenhos passa do prazo de 16,5 ms,
  e por pouco: driver 18, jogo 15, preparo 14.
- **Ressalva:** a cena não tem polícia, ninguém dirige e o console estava a 60 a 80 °C. Na sessão real de 24/12, com 800 a 1.100 desenhos, o
  jogo gastava 20 ms e, com mais de 1.100, 27 ms.
- **Lotes** (`NFSMW_BATCH_CENSUS=1`, `runtime/d3d9_gles/batch_census.h`; 15 janelas da cena, desenhos indexados):

| Desenhos que sobrariam | Cena toda | Janela mais pesada (1.048) |
|---|---|---|
| Só reordenando os que já dividem tudo | 69% | 713 |
| E juntando a geometria em poucos buffers | 41% | 319 |
| E juntando texturas | 22% | 143 |

  82% dos desenhos da janela mais pesada têm menos de 64 triângulos. É contagem do que é compatível, não ganho medido.

**Sessão do jogador na carreira** (26/12, 11 min, 854x480, nível 1, sem reflexo e sem suavização, sem limite): média 47,8 FPS, pior trecho de 2 s 32,2, 55 ou mais
em 23% dos trechos. A thread do jogo foi a etapa mais lenta em 233 de 261 trechos.

| Desenhos | Trechos | FPS | Jogo | Preparo | Driver | Vídeo |
|---|---|---|---|---|---|---|
| 250 a 500 | 20 | 58,6 | 11,9 | 8,1 | 9,8 | 12,4 |
| 500 a 800 | 125 | 52,0 | 16,2 | 11,8 | 13,8 | 14,2 |
| 800 a 1.100 | 87 | 44,2 | 19,4 | 14,8 | 17,1 | 15,7 |
| 1.100 ou mais | 29 | 38,5 | 22,1 | 18,2 | 21,1 | 18,6 |

- **Thread do jogo, regressão a 2016 MHz:** 7,5 ms fixos + 0,61 ms (0,50 a 0,71) por 100 desenhos + 1,8 ms por ms de som (medida indireta de carros e
  polícia). Com 800 desenhos, o desenho é cerca de um terço.
- **Calor:** 84 °C a partir dos 4 minutos; mais da metade dos trechos a 1.608 ou 1.800 MHz.
- **Simulação sobre os mesmos trechos** (estimativa, supõe que nada mais muda): parte de desenho do jogo e driver pela metade, 53 FPS e 55+ em 50% dos
  trechos; só o driver pela metade, quase nada; clock sempre em 2016 MHz, 52. O pior trecho continua em 33.

## 39. Memória pedida com antecedência (26/12/2026)

A ideia era reescrever em ARM64 as 5 funções de desenho mais pesadas. O perfil da cena de benchmark (24/12, 14.680 amostras da thread do jogo) mostrou
que três delas quase não calculam, esperam a memória: 63% (`6E0200`), 78% (`729120`) e 73% (`6DA9B0`) das amostras caem em 12 instruções, quase todas
logo após uma leitura. Nas outras duas (`6C76E0` e `6C8000`, 2,3% da thread somadas) são 28% e 26%: ali reescrever ainda pode ajudar.

- **Leitura adiantada:** uma linha no começo de cada laço (`config/ahead.txt`, `runtime/guest/guest_ahead.h`) pede a memória dos próximos objetos. Só lê.
  A diferença do código traduzido são essas 12 linhas (o laço de desenhos aparece em 8 cópias), em 5,1 milhões.
- **Atalho dos objetos de vídeo:** descartar uma textura invalidava os atalhos de todos os objetos, e a busca no mapa era 2,0% da thread. Agora só o
  do objeto descartado cai (`runtime/guest/handle_cache.h`).
- **Teto esperado:** essas esperas somam uns 6 a 7% da thread do jogo, cerca de 1 ms por quadro. O ganho real só sai da medição.

**Medido no console** (cena de benchmark, 426x240, versões alternadas, 2 rodadas de cada): o ganho existe e é pequeno.

| | 1.2 | Nova |
|---|---|---|
| FPS | 58,5 / 58,6 | 58,8 / 58,5 |
| Lógica, quadros com 800 a 1.100 desenhos (ms) | 13,69 / 13,63 | 13,49 / 13,54 |
| Lógica, quadros com mais de 1.100 desenhos (ms) | 17,09 / 17,19 | 16,74 / 16,66 |

- Parte da thread do jogo, perfil de 24/12 contra o de hoje (programas e resolução diferentes, 1 rodada cada): busca de objetos 2,0% para 0,5%;
  `6E0200` 3,6% para 2,3%; `729120` 2,0% para 1,5%; `6DA9B0` 1,9% para 1,5%. `729640`, que faz os pedidos de cenário, subiu de 0,3% para 1,2%.
- As médias por trechos de 120 quadros do log mostram mais (0,6 a 1,0 ms), mas são poucos trechos; vale a conta por quadro acima.
- **Conclusão:** não aproxima dos 60. O teto de 1 ms estimado antes não se confirmou: saíram 0,1 a 0,5 ms, só nas cenas cheias.

## 40. Resolução automática (`NFSMW_DYNAMIC_RES`, no menu, 26/12/2026)

- **O que faz** (`common/scene_scale.h`): cidade e carros são desenhados num canto do quadro (primeira versão: 7/8 ou 6/8 de cada lado; agora em percentual, abaixo) enquanto o vídeo está perto
  do limite. A cópia que o próprio jogo faz da cena pronta amplia; última passada, painel e menus ficam no tamanho cheio. Trocar não cria nem apaga nada.
- **Quando:** desce com dois quadros seguidos acima de 85% do tempo do quadro; sobe um degrau após 45 quadros com folga (até 480 se tiver de descer logo).
- **Custo do vídeo por quadro:** a hora em que o sistema marca o fim (`EGL_ANDROID_native_fence_sync`). Olhar pela thread que mostra a imagem dá
  valor alto demais (ela chega tarde) e `GL_TIMESTAMP` do Mali dá baixo demais (marca antes de o desenho acabar). Sem essa extensão, não age.
- **Troca forçada a cada 45 quadros:** 296 a 299 de cada 300 quadros com 2 atualizações na tela depois do carregamento, igual a sem troca.

Cena de benchmark, 1280x720, suavização 2x, limite de 30, alternadas, 2 rodadas de cada:

| | FPS | quadros > 50 ms | 1% piores | trecho dos 40 a 45 s |
|---|---|---|---|---|
| Desligada | 29,3 / 29,5 | 44 / 42 | 64 / 54 ms | 23 / 25 FPS |
| Ligada | 30,1 / 30,1 | 4 / 3 | 44 / 44 ms | 29 / 29 FPS |

- Cerca de metade dos quadros ficou reduzida (35% em 540 linhas, 13% em 630).
- **Imagens** em 540 fixo contra 720: sem deslocamento, faixa ou borda. A cena não tem painel: **falta conferir** painel, menus, chuva e perseguição jogando.
- **Não ajuda** quando a lógica do jogo ou o carregamento seguram.
- Medições: `NFSMW_SCENE_SCALE=<percentual>` ou `alt` e `NFSMW_SCENE_SCALE_LOG=1`.

**Partida do usuário** (13 minutos, 720p, suavização 2x, limite de 30, até 1.900 desenhos):

- 30,2 FPS até 1.100 desenhos, 29,9 até 1.500 e 27,3 acima disso; 97% dos quadros com 2 atualizações na tela.
- Acima de 1.500 desenhos quem segura é o processador: jogo 30 ms, driver 32 ms, a 84 °C e 1,6 GHz. Mais redução não ajudaria.
- **Defeito achado:** 82% dos quadros em 540 linhas, mesmo com o vídeo folgado (16 a 18 ms). Para subir, a regra pedia até 720 quadros seguidos sem nenhum
  lento. Agora um quadro lento isolado só atrasa um pouco a volta. A mesma partida, simulada: 720 em 13%, 630 em 47%, 540 em 40%.
- Cena de benchmark com a correção (2 rodadas): 30,1 e 30,2 FPS, 3 e 2 quadros acima de 50 ms, 540 em 21% dos quadros (antes 35%).

**Em percentual (pedido do usuário):** a cena anda de 5 em 5% de cada lado, da resolução escolhida até o mínimo do menu (`NFSMW_DYNAMIC_RES_MIN`, 95 a 50,
padrão 75). Assim vale para qualquer tela. Desce direto ao tamanho que a conta pede e sobe até 10% por vez. Ligada por padrão; as duas opções mudam na hora.

| Cena de benchmark, 720p, 1 rodada cada | FPS | quadros > 50 ms | tamanho médio | tamanho cheio |
|---|---|---|---|---|
| Mínimo 75% | 30,1 | 5 | 93% | 57% dos quadros |
| Mínimo 50% (chegou a 60%) | 30,2 | 3 | 90% | 55% dos quadros |

- 640x480 com 50% fixo (320x240): imagem inteira e sem erro, mas borrada. **Não medido em um R36S.**
- Se o driver não informa quando o quadro termina (`EGL_ANDROID_native_fence_sync`), a opção aparece no menu e não age; o log diz.
- O rodapé do menu mostra o autor e a versão (`kPortVersion` em `settings_menu.h`: tirar o "(teste)" ao publicar).

## 41. Fluidez a 30 FPS: relógio, fila e desfoque (26/12/2026)

**Relógio do jogo** (`common/steady_time.h`): o mundo anda em passos de 1/60 s e a tela do RG52 Mini atualiza a 60,50 Hz. A cada 2 s um quadro andava um passo
em vez de dois: um tranco com o contador parado em 30. Com o ritmo da tela ativo, cada atualização vale um passo. O jogo fica 0,8% mais rápido nesse console,
**inclusive o cronômetro**. Só dirigindo e em telas de 59 a 61 Hz; nas outras fica como era.

**Fila de quadros prontos** (`present_pacer.h`): depois de um tranco sobravam quadros prontos na fila, e o carro respondia com atraso por dezenas de segundos.
Antes, um quadro era mostrado mais cedo a cada 120 ou mais, e muitas vezes nem isso acontecia (a cópia para a tela espera o vídeo, ocupado com o quadro
seguinte). Agora o jogo espera uma atualização antes de começar o próximo quadro e a tela segue igual. Se logo depois um quadro perde a vez, a regra espera mais.

**Controle:** lido no instante em que o quadro começa, não mais a cada 5 ms.

| Cena de benchmark, 720p, 1 rodada cada | Antes | Agora |
|---|---|---|
| Quadros com 1 passo do mundo em vez de 2 | 25 | 0 |
| Atraso do controle até a tela, trecho típico | 65 ms | 63 ms |
| O mesmo, depois do trecho pesado | 123 ms | 65 ms |
| FPS | 30,1 | 30,0 |

O trecho pesado em si continua com até uns 100 a 150 ms. O tempo que o painel leva para acender não entra na conta.

**Desfoque de velocidade** (`NFSMW_EDGE_BLUR`, no menu, ligado): na última passada do próprio jogo, antes do painel. Só os lados da imagem, na direção do centro;
começa a uns 80 km/h da câmera e chega ao máximo a uns 200. Vídeo por quadro, média: 22,7 ms sem, 22,8 ms com; travado no máximo a cena toda, 23,3 ms.
O do jogo custa uns 10% do FPS e segue desligado. Na cena a câmera quase não anda para a frente.

**Refeito em 26/12**, porque o usuário jogou e não percebia: agora vai de 40 a 160 km/h, com alcance 2,5 vezes maior (0,075; "Forte" 0,130) e
5 leituras com início sorteado por pixel, para não aparecerem cópias. Pior caso, travado no máximo a cena toda, uma rodada de cada: 1442 quadros
sem e 1440 com, a 30 FPS; a resolução automática ficou em média em 87% em vez de 93%.

**FSR removido** a pedido do usuário (seções 27 e 28 ficam como histórico): tirava uns 20% do FPS e não era usado.

## 42. Nitidez do asfalto (26/12)

O jogo só pede o filtro anisotrópico no nível "Alto" de texturas, e o port o tratava como linear comum. Agora `NFSMW_ROAD_FILTER` (menu, na hora) o
liga só nas texturas do chão, reconhecidas pelo nome que têm nos arquivos do jogo (`road_texture.h`): `sub_006DDD90` cria a textura com a
descrição dela em `esi`. Pintadas de rosa num teste, cobriram a rua toda.

Cena de benchmark, 720p, FPS livre, sem resolução automática, console com ventilador (2016 MHz o tempo todo):

| Nível | Quadros | Diferença |
|---|---|---|
| Original, 2 rodadas | 1979 e 1981 | |
| 2x | 1972 | -0,4% |
| 4x | 1954 | -1,3% |
| 8x | 1930 | -2,5% |
| 4x trilinear | 1934 | -2,3% |
| 8x trilinear | 1897 | -4,2% |

Na imagem o 4x já define as faixas e o 8x acrescenta pouco: 4x é o padrão nos consoles fortes; nos fracos vem desligado, porque não foi medido neles. O trilinear ficou de fora.
Uma primeira série não valeu: `glGetFloatv` corria fora da thread do GL e o filtro ficava desligado ("up to 1 samples" no log).

**Calor:** na partida do usuário sem ventilador (12,9 min) o console ficou em 82 °C em média, 86 no pico, e o processador abaixo de 2016 MHz em 41% das
leituras (mínimo 1200). Trechos abaixo de 29 FPS: 3 de 98 no clock máximo, 11 de 69 abaixo dele. As cenas de benchmark, curtas, não chegam a esse calor.
