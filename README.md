# NFS Most Wanted (2005) para ARM64

![Port nativo ARM64 de Need for Speed: Most Wanted, Ultimate Edition, em português, para consoles com processador Rockchip: 30 FPS em média no RG52 Mini, testado também no R36S, com ROCKNIX e dArkOS](docs/img/capa.jpg)

Port nativo da versão de PC de *Need for Speed: Most Wanted* (2005) para consoles portáteis Linux ARM64. Foi feito e
testado no **RG52 Mini** (RK3562, Mali-G52, 2 GB de RAM) com **dArkOS** e **ROCKNIX**.

O código x86 do jogo é traduzido para C e compilado para ARM64, e o Direct3D 9 vira OpenGL ES. Não usa Wine, Box86, FEX
nem DXVK.

**[Baixar o COMPILE SEU NFS MW para Windows](https://github.com/workmarcelomelo-eng/NFS-MW2005-ARM/releases/latest)**: escolha a
pasta do jogo e onde salvar, e ele monta o port para o seu console.

> **O jogo não está aqui.** Este repositório não tem arquivos do jogo, nem o executável do port pronto, porque ele é gerado a
> partir do `speed.exe`. Você precisa da sua própria cópia do jogo para PC e compila o port com ela.

*English: native ARM64 Linux port of the 2005 PC game, by static recompilation. No game files and no prebuilt binary are
included: you build it from your own `speed.exe`, on Windows with the program in Releases or on Linux. Free for noncommercial
use, with credit (PolyForm Noncommercial 1.0.0).*

| Tela inicial, com o botão do console | Menu da corrida rápida, com os ícones do console |
|---|---|
| ![Tela inicial](docs/img/tela-inicial.jpg) | ![Menu da corrida rápida](docs/img/menu-principal.jpg) |

| SMS da carreira | Bio de um rival da Blacklist |
|---|---|
| ![SMS da carreira](docs/img/sms.jpg) | ![Bio de um rival](docs/img/bio.jpg) |

| Mapa | Peças de desempenho |
|---|---|
| ![Mapa](docs/img/mapa.jpg) | ![Peças de desempenho](docs/img/pecas.jpg) |

| Escolha da corrida rápida | Passeio livre na cidade |
|---|---|
| ![Escolha da corrida rápida](docs/img/corrida-rapida.jpg) | ![Passeio livre na cidade](docs/img/corrida-cidade.jpg) |

| Menu de ajustes do port | Opções avançadas de vídeo |
|---|---|
| ![Menu de ajustes](docs/img/menu-ajustes.jpg) | ![Opções avançadas](docs/img/menu-avancado.jpg) |

Imagens capturadas durante os testes.

## Tradução

**Em português do Brasil:** legendas nos vídeos da carreira, menus, mensagens, SMS, bios da Blacklist e dicas. A tradução é deste
projeto e nenhum arquivo do jogo é alterado. As vozes continuam em inglês, e as falas do rádio da polícia não têm legenda.

São 2.326 textos. No menu do port, **Textos e legendas** troca entre português e o inglês original; vale ao abrir o jogo de novo.
Nomes de pistas, carros e marcas ficam como no original.

## Atalhos do port

![Controles do menu do port: Select + X abre ou fecha, direcional escolhe e muda, B entra na página, A volta ou fecha](docs/img/controles-menu.jpg)

| Atalho | O que faz |
|---|---|
| Select + X (botão de cima) | Abre ou fecha o menu de ajustes do port |
| Select + R3 | Liga ou desliga o contador de FPS |
| Select + Start | Sai do jogo |
| X (botão de cima), na corrida | Speedbreaker |
| Analógico direito, nos menus | Move a seta do mouse, que some sozinha quando parada |
| R3, com a seta na tela | Clique do mouse |
| R3, sem a seta | Abre ou fecha o teclado na tela |
| Direcional para os lados, no mapa | Zoom |
| L2 e R2, no mapa | Troca a lista ao lado do mapa |

## Imagem

Tudo isto fica no menu do port, já escolhido para cada console:

- **Suavização de serrilhado:** 2x nos consoles fortes; também 4x ou desligada.
- **Resolução automática:** nas cenas pesadas, só a cidade e os carros baixam um pouco de resolução e depois voltam. No menu, liga, desliga e escolhe o mínimo, de 95% a 50%.
- **Nitidez do asfalto:** filtro anisotrópico só no chão, para as faixas e a rua à frente não virarem um borrão. No menu: original, 2x, 4x ou 8x.
- **Desfoque de velocidade:** só nos lados da imagem e crescendo com a velocidade, para 30 FPS parecerem mais fluidos. No menu: normal, forte ou desligado.
- **Vinis redesenhados:** a pintura de cada carro é refeita com mais definição na hora, sem mexer nos arquivos do jogo (esta fica só em `nfsmw.cfg`).
- **Cores e iluminação:** paleta moderna, luzes fortes mais suaves e ajuste fino; as cores originais continuam no menu.
- **Sombra do carro** inteira, sem buracos na calçada e nas ladeiras, em cinco tons.

O port também dá mais luz às partes escuras da imagem e ao lado do carro sem sol, sem ajuste.

Prints tirados no RG52 Mini, em 1280x720:

| Área industrial | Ladeira para a cidade |
|---|---|
| ![Área industrial](docs/img/rua-industrias.jpg) | ![Ladeira para a cidade](docs/img/ladeira-cidade.jpg) |

| Perseguição a 154 km/h | Chuva a 114 km/h |
|---|---|
| ![Perseguição da polícia](docs/img/perseguicao.jpg) | ![Chuva](docs/img/chuva.jpg) |

| Tempo fechado a 135 km/h | Metas da carreira |
|---|---|
| ![Tempo fechado](docs/img/tempo-fechado.jpg) | ![Metas da carreira](docs/img/metas.jpg) |

| Vinil do jogo | Vinil redesenhado |
|---|---|
| ![Vinil do jogo](docs/img/vinil-antes.jpg) | ![Vinil redesenhado](docs/img/vinil-depois.jpg) |

## Estado atual

Funciona: menus, vídeos, corrida rápida, começo do modo carreira, som, controle e perfil salvo no cartão.

Com o limite de 30 FPS ligado, no RG52 Mini em 1280x720 e nível gráfico 2 com reflexos, no ROCKNIX (26/12/2026):

| Sessão | FPS |
|---|---|
| Duas partidas, 19 minutos dirigindo a até 279 km/h, a primeira ainda sem a nitidez do asfalto | média 30,1, 29 ou mais em 94% dos trechos de 4 s, pior trecho 24,7 |

Sem limite de quadros, medido em uma versão anterior, mais lenta (valores medianos):

| Cena | FPS |
|---|---|
| Corrida leve, 300 a 600 objetos desenhados por quadro | 34 a 38 |
| Corrida pesada, mais de 900 objetos | cerca de 27 |
| Vídeo de abertura da carreira | 29 a 37, com um trecho em 20 |

Limitações conhecidas:

- Não mantém 60 FPS em corrida. O limite é o chip de vídeo; na cena de teste, o processador sozinho daria perto de 58.
- Mesmo com o limite de 30 FPS, as cenas mais cheias ainda caem para 25 a 29, mais ainda com o console quente.
- As sombras do nível gráfico alto deixam a cena escura e por isso não aparecem no menu.
- O modo carreira não foi jogado até o fim.
- O jogo usa perto de 800 MB de memória. No R36S, que tem 1 GB, um jogador relatou 20 a 25 FPS.
- Sem modo online. As telas dele continuam em inglês.

## Jeito fácil, no Windows

![Janela do COMPILE SEU NFS MW](docs/img/compile-seu-nfs-mw.png)

O **COMPILE SEU NFS MW** gera o port a partir do seu jogo, sem instalar nada:
[baixe o zip](https://github.com/workmarcelomelo-eng/NFS-MW2005-ARM/releases/latest), extraia tudo, abra `COMPILE SEU NFS MW`, escolha a
pasta do jogo e onde salvar (o cartão SD do console ou uma pasta do PC) e clique em COMPILAR. Passo a passo:
[montador/LEIA-ME.txt](montador/LEIA-ME.txt). Como o zip é feito e o que vai dentro: [montador/README.md](montador/README.md).

Testado no RG52 Mini (RK3562) com dArkOS e com ROCKNIX. Pode funcionar em outros consoles com chip Rockchip, mas sem garantia: na primeira vez que abre, o port reconhece o processador e a tela e escolhe os ajustes. Um jogador testou no R36S e relatou 20 a 25 FPS; esse console tem só 1 GB de memória.

## Como compilar no Linux

Você precisa de Ubuntu 22.04 (serve no WSL) e do `speed.exe` com este SHA-1; outra versão é recusada:

```
eb0a5d2c505ca0f18dee1c33988a1de413a0c824
```

1. Instale as ferramentas. As bibliotecas ARM64 vêm do repositório `ports.ubuntu.com`; as linhas que já existem em
   `/etc/apt/sources.list` precisam de `[arch=amd64]`.

   ```bash
   sudo dpkg --add-architecture arm64
   echo "deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports jammy main restricted universe multiverse
   deb [arch=arm64] http://ports.ubuntu.com/ubuntu-ports jammy-updates main restricted universe multiverse" \
     | sudo tee /etc/apt/sources.list.d/arm64.list
   sudo apt update
   sudo apt install git cmake build-essential g++-aarch64-linux-gnu python3-pip qemu-user-static \
     libsdl2-dev:arm64 libegl-dev:arm64 libgles-dev:arm64
   pip3 install "capstone==5.*" pefile pytest
   ```

2. Baixe o tradutor [pcrecomp](https://github.com/sp00nznet/pcrecomp) e aplique as correções deste repositório:

   ```bash
   git clone https://github.com/workmarcelomelo-eng/NFS-MW2005-ARM.git
   cd NFS-MW2005-ARM
   git clone https://github.com/sp00nznet/pcrecomp.git third_party/pcrecomp
   cd third_party/pcrecomp
   git checkout 35548b8
   git am ../../patches/pcrecomp/*.patch
   cd ../..
   ```

   O `git am` pede `user.name` e `user.email` configurados no git.

3. Traduza o jogo para C e compile (alguns minutos cada etapa):

   ```bash
   bash lift/run_lift.sh /caminho/para/speed.exe
   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=toolchain-aarch64.cmake -DCMAKE_BUILD_TYPE=Release
   cmake --build build -j$(nproc)
   ```

   O resultado é `build/nfsmw.aarch64`. Ele contém código traduzido do jogo: use só com a sua cópia e não o distribua.

## Como instalar no console

Só para quem compilou no Linux; o programa do Windows já faz isto.

1. Copie o conteúdo de `package/` para `roms/ports/nfsmw/` no cartão.
2. Coloque `nfsmw.aarch64` na mesma pasta.
3. Copie os arquivos do seu jogo para `roms/ports/nfsmw/gamedata/`.
4. Se o jogo não aparecer na lista, mova `NFSMW.sh` para `roms/ports/`.

Detalhes, ajustes e problemas comuns: [package/README.md](package/README.md).

O jogo vem com o limite de 30 FPS ligado: o console esquenta menos e o jogo fica mais estável. No menu do port, **Limite de FPS** troca entre 30 FPS e sem limite na hora, sem reabrir o jogo.

**No dArkOS, prefira jogar fora do carregador.** O sistema baixa a velocidade do processador quando o console esquenta. No nosso teste no RG52 Mini, uma partida no carregador começou bem e depois travou (26 FPS em média); outra, fora do carregador e com o console frio no começo, ficou em 30 FPS.

O jogo é a versão de PC e mostraria teclas de teclado nos menus. O port mostra no lugar os botões do console. Em
**Ícones dos botões**, no mesmo menu, dá para trocar por Xbox, PlayStation ou pelas teclas originais. A frase da tela inicial acompanha.

## Correção em destaque

Asfalto preto nas ruas com sombra de prédio, antes (esquerda) e depois (direita):

![Asfalto antes e depois da correção](docs/img/asfalto-antes-depois.jpg)

As medições e as outras correções estão em [docs/PERFORMANCE.md](docs/PERFORMANCE.md).

## Pastas

| Pasta | Conteúdo |
|---|---|
| `lift/`, `config/`, `patches/` | Tradução do `speed.exe` para C |
| `runtime/` | Parte do Windows recriada: Direct3D 9, som, controle, arquivos |
| `package/` | Pacote para o console (script de abertura e ajustes) |
| `montador/` | COMPILE SEU NFS MW, o programa para Windows |
| `text/` | Textos em português e o script que os prepara |
| `tests/` | Testes automáticos |
| `docs/` | Medições e notas técnicas |

## Licença e créditos

**Uso livre, sem fins lucrativos e com crédito.** O que é deste projeto está sob a
[PolyForm Noncommercial 1.0.0](LICENSE) (texto oficial em inglês). Em resumo:

- **Pode** usar, estudar, mudar e compartilhar de graça.
- **Não pode** vender nem usar para ganhar dinheiro, sozinho ou junto de um console ou cartão SD.
- **Quem republicar, com ou sem mudanças,** precisa levar junto a licença e a linha de crédito:
  `Required Notice: Copyright (c) 2026 workmarcelomelo-eng (https://github.com/workmarcelomelo-eng/NFS-MW2005-ARM)`

As versões 1.0, 1.1 e 1.2 saíram sob a licença MIT, que continua valendo para as cópias delas.

Partes vindas de outros projetos mantêm os créditos e as licenças delas, listados
em [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Need for Speed, Most Wanted e EA são marcas da Electronic Arts Inc. Este projeto não tem ligação com a EA nem aprovação dela. A
licença não cobre o jogo nem as imagens dele mostradas aqui.
