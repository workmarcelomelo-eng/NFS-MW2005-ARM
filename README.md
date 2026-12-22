# NFS Most Wanted (2005) para ARM64

Port nativo da versão de PC de *Need for Speed: Most Wanted* (2005) para consoles portáteis Linux ARM64. Foi feito e
testado no **RG52 Mini** (RK3562, Mali-G52, 2 GB de RAM) com **ROCKNIX**.

O código x86 do jogo é traduzido para C e compilado para ARM64, e o Direct3D 9 vira OpenGL ES. Não usa Wine, Box86, FEX
nem DXVK.

> **O jogo não está aqui.** Este repositório não tem arquivos do jogo, nem o executável pronto, porque ele é gerado a
> partir do `speed.exe`. Você precisa da sua própria cópia do jogo para PC e compila o port com ela.

*English: native ARM64 Linux port of the 2005 PC game, by static recompilation. No game files and no prebuilt binary are
included: you build it from your own `speed.exe`. Code under MIT.*

| Corrida em 1280x720 | Corrida em 854x480, com contador de FPS |
|---|---|
| ![Corrida rápida na cidade](docs/img/corrida-cidade.jpg) | ![Corrida com o contador de FPS](docs/img/corrida-fps.jpg) |

| Menu de ajustes do port | Opções avançadas de vídeo |
|---|---|
| ![Menu de ajustes](docs/img/menu-ajustes.jpg) | ![Opções avançadas](docs/img/menu-avancado.jpg) |

Imagens capturadas durante os testes.

## Estado atual

Funciona: menus, vídeos, corrida rápida, começo do modo carreira, som, controle e perfil salvo no cartão.

Medido no RG52 Mini, em 1280x720, nível gráfico 1 com reflexos e sem limite de quadros (valores medianos).

| Cena | FPS |
|---|---|
| Corrida leve, 300 a 600 objetos desenhados por quadro | 34 a 38 |
| Corrida pesada, mais de 900 objetos | cerca de 27 |
| Vídeo de abertura da carreira | 29 a 37, com um trecho em 20 |

Limitações conhecidas:

- Não mantém 60 FPS em corrida. Nas cenas pesadas o limite é o processador.
- Com o limite de 30 FPS (menu do port), a corrida fica em 30 a maior parte do tempo, com quedas para 28 a 29 nas
  cenas mais cheias.
- As sombras do nível gráfico alto deixam a cena escura e por isso não aparecem no menu.
- O modo carreira não foi jogado até o fim.
- O jogo usa perto de 800 MB de memória. Aparelhos com 1 GB, como o R36S, não foram testados.
- Sem modo online.

## Jeito fácil, no Windows

O **COMPILE SEU NFS MW** gera o port a partir do seu jogo, sem instalar nada: extraia o zip, abra `COMPILE SEU NFS MW`, escolha a
pasta do jogo e onde salvar (o cartão SD do console ou uma pasta do PC) e clique em COMPILAR. Passo a passo:
[montador/LEIA-ME.txt](montador/LEIA-ME.txt). Como o zip é feito e o que vai dentro: [montador/README.md](montador/README.md).

Testado no RG52 Mini (RK3562) com ROCKNIX. Pode funcionar em outros consoles com chip Rockchip, em ROCKNIX ou dArkOS, mas sem
garantia. Aparelhos com 1 GB de memória, como o R36S, provavelmente não rodam bem.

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

1. Copie o conteúdo de `package/` para `roms/ports/nfsmw/` no cartão.
2. Coloque `nfsmw.aarch64` na mesma pasta.
3. Copie os arquivos do seu jogo para `roms/ports/nfsmw/gamedata/`.
4. Se o jogo não aparecer na lista, mova `NFSMW.sh` para `roms/ports/`.

Detalhes, ajustes e problemas comuns: [package/README.md](package/README.md).

| Atalho | O que faz |
|---|---|
| Select + X (botão de cima) | Abre o menu de ajustes do port |
| Select + R3 | Liga ou desliga o contador de FPS |
| Select + Start | Sai do jogo |

No menu do port, **Limite de FPS** troca entre sem limite e 30 FPS na hora, sem reabrir o jogo.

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
| `tests/` | Testes automáticos |
| `docs/` | Medições e notas técnicas |

## Licença e créditos

O código está sob a [licença MIT](LICENSE). Partes vindas de outros projetos mantêm os créditos e as licenças delas, listados
em [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Need for Speed, Most Wanted e EA são marcas da Electronic Arts Inc. Este projeto não tem ligação com a EA nem aprovação dela. A
licença MIT não cobre o jogo nem as imagens dele mostradas aqui.
