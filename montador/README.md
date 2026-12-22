# COMPILE SEU NFS MW (montador para Windows)

`COMPILE SEU NFS MW.exe` (feito de `abrir.cs`, com o ícone de `make_icone.py`) abre a janela (`janela.ps1`, PowerShell e WPF, que todo Windows 10 e 11 já tem). Ela só mostra e
pergunta; quem trabalha é `montar.py`, com o Python que vai junto, em quatro etapas: conferir o jogo, traduzir o `speed.exe`
para C (`lift/`), compilar com o GCC da Arm e salvar na pasta escolhida. As instruções para o jogador estão em `LEIA-ME.txt`.

Sem a janela, no Prompt de Comando, dentro da pasta extraída:

```
ferramentas\python\python.exe port\montador\montar.py "C:\pasta do jogo" "E:\"
```

## Como gerar o zip

1. Se `runtime/` ou o CMake mudaram, compile no Linux e atualize a lista de compilação:

   ```bash
   cmake build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
   python3 montador/gerar_lista.py build
   ```

2. Baixe as ferramentas da tabela abaixo e confira o SHA-256.
3. Rode `python montador/empacotar.py` (os argumentos estão no começo do arquivo).

O zip não pode conter nada do jogo: só entram arquivos registrados no git, o tradutor e as ferramentas.

## Ferramentas incluídas

| Ferramenta | Arquivo | SHA-256 | Licença |
|---|---|---|---|
| [Arm GNU Toolchain 11.3.Rel1](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (parte: só C e C++) | `arm-gnu-toolchain-11.3.rel1-mingw-w64-i686-aarch64-none-linux-gnu.zip` | `7a62d91e9e3cbf0070857ff26cf94ef4e2114f3bf9a4cc9057ccb87a600c6b72` | GPL-3.0 com exceção de runtime (GCC), GPL-3.0 (binutils), LGPL-2.1 (glibc) |
| [Python 3.12.10 embutido](https://www.python.org/downloads/release/python-31210/) | `python-3.12.10-embed-amd64.zip` | `4acbed6dd1c744b0376e3b1cf57ce906f9dc9e95e68824584c8099a63025a3c3` | PSF |
| [capstone 5.0.7](https://pypi.org/project/capstone/5.0.7/) | `capstone-5.0.7-py3-none-win_amd64.whl` | `4ab8bcb7da8f221ff45926ca168ca33e76f7237d06fbf3c10780002faa2670e1` | BSD-3-Clause |
| [pefile 2024.8.26](https://pypi.org/project/pefile/2024.8.26/) | `pefile-2024.8.26-py3-none-any.whl` | `76f8b485dcd3b1bb8166f1128d395fa3d87af26360c2358fb75b80019b957c6f` | MIT |
| [pcrecomp](https://github.com/sp00nznet/pcrecomp) `35548b8` com `patches/pcrecomp` | | | MIT |

O código-fonte do GCC, do binutils e da glibc desta versão está na mesma página da Arm, em "Source code", e as revisões exatas
no arquivo `*-manifest.txt` dentro de `ferramentas/gcc`.

Os textos da GPL-3.0, da LGPL-2.1 e da exceção de runtime do GCC estão em `montador/licencas`.
