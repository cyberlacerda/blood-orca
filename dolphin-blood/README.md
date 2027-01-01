# Dolphin Blood

Gerenciador de arquivos inspirado no **KDE Dolphin** (núcleo/sem extensões KDE).

- **GUI (Rust + Qt6)**: interface gráfica com layout fiel ao Dolphin (em `../dolphin-blood-gui/`)
- **CLI/núcleo (Blood)**: operações de arquivo e lixeira (`dolphin-blood`)
- **AppImage** (CLI/núcleo) para teste

> A TUI foi removida (jogada na lixeira) para priorizar a fidelidade visual da GUI. O foco agora é GUI + CLI.

## Build

```bash
export PATH="$HOME/.local/blood:$PATH"
cd dolphin-blood
blood check
blood test
blood build -o ./dolphin-blood
```

## Uso (GUI)

A interface visual (estilo Dolphin) fica em `../dolphin-blood-gui/` (Rust + Qt6):

```bash
cd ../dolphin-blood-gui
cargo run -- /caminho
```

> A TUI foi removida. Use a GUI para experiência visual tipo Dolphin, ou a CLI abaixo para operações/script.

## Uso (CLI)

```bash
./dolphin-blood --help
./dolphin-blood --version
./dolphin-blood ls --long .
./dolphin-blood info ./arquivo.txt
./dolphin-blood search . nome
./dolphin-blood mkdir ./nova-pasta
./dolphin-blood touch ./novo.txt
./dolphin-blood cp origem destino
./dolphin-blood mv origem destino
./dolphin-blood rename antigo.txt novo.txt
./dolphin-blood ln -s alvo link
./dolphin-blood readlink ./link
./dolphin-blood duplicate ./arquivo.txt
./dolphin-blood bookmark-add /caminho "Meu Local"
./dolphin-blood bookmark-rm /caminho
./dolphin-blood trash arquivo.txt
./dolphin-blood trash-list
./dolphin-blood trash-restore nome-na-lixeira
./dolphin-blood trash-delete nome-na-lixeira
./dolphin-blood trash-empty
./dolphin-blood rm --permanent arquivo.txt
./dolphin-blood cp -f origem destino   # sobrescreve se existir
./dolphin-blood mv -f origem destino   # sobrescreve se existir
```

## AppImage

O projeto inclui `dolphin-blood-x86_64.AppImage` (build de teste).

```bash
chmod +x ./dolphin-blood-x86_64.AppImage
./dolphin-blood-x86_64.AppImage
```

Se o AppImage não montar no sistema:

```bash
APPIMAGE_EXTRACT_AND_RUN=1 ./dolphin-blood-x86_64.AppImage
```

## Notas / limites atuais

- Núcleo/CLI em Blood (não usa KIO/KDE libs).
- A GUI (Rust+Qt6) ainda está em evolução para máxima fidelidade ao Dolphin.
- O núcleo CLI cobre o básico do Dolphin (navegar/listar, info, copiar/mover/renomear, duplicar, links, chmod, lixeira, busca, locais/favoritos). Sem KIO/rede.
- GUI ainda está sendo finalizada em Rust+Qt6 para máxima fidelidade visual/fluxo.
- `cp`/`mv` no CLI recusam sobrescrever por padrão; use `-f` para sobrescrever.
- `rename` recusa destino já existente.
