# Context menus by place and kind of item

What the menus show for each kind of item in each place, in the Windows 11 look and in the classic look. Reference: Windows 11 build 26300 (pt-BR), 2026-12-25,
236 menus read from the real windows. The rows that were compared are in `tests/ctxmenu/windows-menus.json`; `tests/ctxmenu/tst_menumatrix.cpp` opens the same
menus of the application (real window, real right click) and compares them row by row: order, separators, default row, grey rows, shortcuts and icon row.

The rows and their order live in one table, `pcmanfm/explorermenurules.cpp`: one line per (place, kind). The table only names rows. A row whose action does not
exist for the target (no terminal configured, no program to mount an image, a folder that cannot be written) is not in the menu. The navigation pane and the drives
of This PC have their own tables (`explorernavmenu.cpp`, `explorercomputermenu.cpp`; see `sidebar-menu-reference.md` and `this-computer-page.md`).

Rules measured on Windows and followed here:

- Shift + right click opens the classic menu at once. With or without Shift or Ctrl, the menu is the one of the item under the pointer: an item outside the
  selection is selected first, one inside it keeps the whole selection. (Ctrl + right click was not measured on Windows.)
- In the classic menu only Open in Terminal and Empty Recycle Bin have a picture; in the Windows 11 look every row that has a drawing shows it.
- A file that no program opens has **Abrir com** (Open with) as its default row, not Abrir (Open).
- What cannot be done to the item (Cut, Delete, Rename on read-only media) is not in the menu; it is not shown grey. Paste is not on a folder when the clipboard has no
  files; on the empty area it is always there, grey when there is nothing to paste.
- Home shows references to items that live somewhere else: Cut, Delete and Rename are never there.
- In the Recycle Bin the default action of an item is Properties; the item is not opened.
- Create shortcut, where the folder cannot be written, asks and puts the shortcut on the Desktop.

## Tables

What the application shows, read by the test. `·` separates rows, `‖` is a separator line, `▸` a submenu, bold the default row, `[...]` the icon row.
Rows that depend on the system (a terminal, a text editor, a program to mount images, a way to set the wallpaper) are the ones of the test environment.

### Common folder

| Item | Windows 11 look | Classic look |
|---|---|---|
| unknown | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir com · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir com** · Adicionar aos Favoritos ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| txt | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| ini | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| html | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| pdf | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| script | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Confiar neste executável ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| svg | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| jpg | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Definir como fundo da área de trabalho · Girar para a direita · Girar para a esquerda · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Definir como fundo da área de trabalho · Adicionar aos Favoritos ‖ Girar para a direita · Girar para a esquerda ‖ Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| png | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Definir como fundo da área de trabalho · Girar para a direita · Girar para a esquerda · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Definir como fundo da área de trabalho · Adicionar aos Favoritos ‖ Girar para a direita · Girar para a esquerda ‖ Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| gif | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Definir como fundo da área de trabalho · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Definir como fundo da área de trabalho · Adicionar aos Favoritos ‖ Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| mp3 | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| mp4 | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| zip | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Extrair Tudo… · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos ‖ Extrair Tudo… · Extrair aqui · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| 7z | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Extrair Tudo… · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos ‖ Extrair Tudo… · Extrair aqui · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| elf | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Abrir com ▸ · Adicionar aos Favoritos ‖ Copiar como caminho ‖ Confiar neste executável ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| iso | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Montar ‖ Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Montar · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| ttf | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos · Instalar · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| lnk-file | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Abrir local do arquivo · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Abrir local do arquivo · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| lnk-folder | [Recortar, Copiar, Renomear, Excluir] Abrir · Abrir em nova guia · Abrir em nova janela · Abrir local de pasta · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Abrir local de pasta · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| folder | [Recortar, Copiar, Renomear, Excluir] Abrir · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| folder/clipboard | [Recortar, Copiar, Colar, Renomear, Excluir] Abrir · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar · Colar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| 2-folders | [Recortar, Copiar, Renomear, Excluir] Abrir · Abrir em nova janela · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| folder+file | [Recortar, Copiar, Renomear, Excluir] Abrir · Abrir em nova janela · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto · Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova janela · Fixar no Acesso rápido · Editar no editor de texto · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| 2-same | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| 2-diff | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| 2-jpg | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Enviar para ▸ · Girar para a direita · Girar para a esquerda · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos ‖ Girar para a direita · Girar para a esquerda ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| background | Exibir ▸ · Classificar por ▸ ‖ Novo ▸ · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Atualizar ‖ Colar (grey) · Abrir no Terminal ‖ Novo ▸ ‖ Propriedades |
| background/clipboard | [Colar] Exibir ▸ · Classificar por ▸ ‖ Novo ▸ · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Atualizar ‖ Colar · Abrir no Terminal ‖ Novo ▸ ‖ Propriedades |

### Read-only folder

| Item | Windows 11 look | Classic look |
|---|---|---|
| folder | [Copiar] Abrir · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Propriedades |
| background | Exibir ▸ · Classificar por ▸ ‖ Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Atualizar ‖ Colar (grey) · Abrir no Terminal ‖ Propriedades |

### Network folder (a share, mounted)

| Item | Windows 11 look | Classic look |
|---|---|---|
| txt | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| jpg | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Definir como fundo da área de trabalho · Girar para a direita · Girar para a esquerda · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Definir como fundo da área de trabalho · Adicionar aos Favoritos ‖ Girar para a direita · Girar para a esquerda ‖ Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| folder | [Recortar, Copiar, Renomear, Excluir] Abrir · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| background | Exibir ▸ · Classificar por ▸ ‖ Novo ▸ · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Atualizar ‖ Colar (grey) · Abrir no Terminal ‖ Novo ▸ ‖ Propriedades |

### Search results

| Item | Windows 11 look | Classic look |
|---|---|---|
| txt | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Abrir local do arquivo · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Abrir local do arquivo ‖ Propriedades |
| jpg | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Abrir com ▸ · Enviar para ▸ · Definir como fundo da área de trabalho · Girar para a direita · Girar para a esquerda · Abrir local do arquivo · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Definir como fundo da área de trabalho · Adicionar aos Favoritos ‖ Girar para a direita · Girar para a esquerda ‖ Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Abrir local do arquivo ‖ Propriedades |
| folder | [Recortar, Copiar, Renomear, Excluir] Abrir · Abrir em nova guia · Abrir em nova janela · Abrir local de pasta · Fixar no Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Abrir local de pasta ‖ Propriedades |
| 2-diff | [Recortar, Copiar, Renomear, Compartilhar, Excluir] Abrir · Enviar para ▸ · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar · Copiar ‖ Criar atalho · Excluir · Renomear ‖ Propriedades |
| background | Exibir ▸ · Classificar por ▸ ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Atualizar ‖ Colar (grey) |

### Home (Início)

| Item | Windows 11 look | Classic look |
|---|---|---|
| tile-known | [Copiar] Abrir · Abrir em nova guia · Abrir em nova janela · Desafixar do Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Desafixar do Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Propriedades |
| tile-frequent | [Copiar] Abrir · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Remover do Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova guia · Abrir em nova janela · Fixar no Acesso rápido · Remover do Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Propriedades |
| 2-tiles | [Copiar] Abrir · Abrir em nova janela · Desafixar do Acesso rápido · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | **Abrir** · Abrir em nova janela · Desafixar do Acesso rápido · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Propriedades |
| recent-txt | [Copiar, Compartilhar] Abrir · Abrir com ▸ · Enviar para ▸ · Abrir local do arquivo · Remover da lista · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Adicionar aos Favoritos · Remover da lista · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Abrir local do arquivo ‖ Propriedades |
| 2-recent | [Copiar, Compartilhar] Abrir · Enviar para ▸ · Remover da lista · Adicionar aos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Mostrar mais opções | **Abrir** · Adicionar aos Favoritos · Remover da lista ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Propriedades |
| favorite-txt | [Copiar, Compartilhar] Abrir · Abrir com ▸ · Enviar para ▸ · Abrir local do arquivo · Remover dos Favoritos · Compactar para… ▸ · Copiar como caminho · Propriedades ‖ Editar no editor de texto ‖ Mostrar mais opções | **Abrir** · Editar no editor de texto · Remover dos Favoritos · Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Criar atalho ‖ Abrir local do arquivo ‖ Propriedades |
| background | Exibir ▸ · Classificar por (grey) ▸ · Agrupar por (grey) ▸ ‖ Mostrar mais opções | Exibir ▸ · Classificar por (grey) ▸ · Agrupar por (grey) ▸ · Atualizar ‖ Colar (grey) |

### This PC (Este Computador), empty area

| Item | Windows 11 look | Classic look |
|---|---|---|
| background | Exibir ▸ · Classificar por ▸ · Agrupar por ▸ ‖ Adicionar um local de rede ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Agrupar por ▸ · Atualizar ‖ Colar (grey) ‖ Adicionar um local de rede |

### Recycle Bin (Lixeira)

| Item | Windows 11 look | Classic look |
|---|---|---|
| txt | [Recortar, Excluir] Restaurar · Propriedades ‖ Mostrar mais opções | Restaurar ‖ Recortar ‖ Excluir ‖ **Propriedades** |
| jpg | [Recortar, Excluir] Restaurar · Propriedades ‖ Mostrar mais opções | Restaurar ‖ Recortar ‖ Excluir ‖ **Propriedades** |
| folder | [Recortar, Excluir] Restaurar · Propriedades ‖ Mostrar mais opções | Restaurar ‖ Recortar ‖ Excluir ‖ **Propriedades** |
| 2-diff | [Recortar, Excluir] Restaurar · Propriedades ‖ Mostrar mais opções | Restaurar ‖ Recortar ‖ Excluir ‖ **Propriedades** |
| background | Exibir ▸ · Classificar por ▸ ‖ Esvaziar Lixeira · Propriedades ‖ Mostrar mais opções | Exibir ▸ · Classificar por ▸ · Atualizar ‖ Colar (grey) · Esvaziar Lixeira ‖ Propriedades |

### Navigation pane

| Item | Windows 11 look | Classic look |
|---|---|---|
| Downloads | [Copiar] Abrir em nova guia · Abrir em nova janela · Desafixar do Acesso rápido · Copiar como caminho · Novo ▸ · Propriedades ‖ Abrir no Terminal ‖ Mostrar mais opções | Expandir (grey) ‖ Desafixar do Acesso rápido · Abrir em nova guia · Abrir em nova janela · Abrir no Terminal ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Copiar ‖ Novo ▸ ‖ Propriedades |
| Este Computador | Expandir ‖ Abrir em nova guia · Abrir em nova janela · Adicionar um local de rede ‖ Mostrar mais opções | **Expandir** ‖ Abrir em nova guia · Abrir em nova janela ‖ Adicionar um local de rede |
| Início | Abrir em nova guia · Abrir em nova janela · Fixar pasta atual em Acesso rápido ‖ Mostrar mais opções | Expandir (grey) ‖ Abrir em nova guia · Abrir em nova janela · Fixar pasta atual em Acesso rápido |
| background | Expandir todas as pastas · Expandir para pasta atual | Expandir todas as pastas · Expandir para pasta atual |

Shift + right click adds to the classic menu: Selecionar tudo (Select all) and Mostrar arquivos ocultos (Show hidden files) on the empty area; Abrir com (Open with) and
Novo (New) on a folder. They are functions of this application that the measured menus do not have.

## Adapted

| Windows row | Here | Why |
|---|---|---|
| Compartilhar com ▸ (Share with) | Enviar para ▸ (Send to) | the real destinations of this system |
| Editar no Bloco de Notas (Edit in Notepad) | Editar no editor de texto (Edit in the text editor) | the default text editor; on text files only, unless the option of the menu editor says otherwise |
| Montar (Mount), default row of a disk image | second row, after Abrir (Open) | a double click opens the image with the program associated with it. Uses `gnome-disk-image-mounter`; no row without it |
| (no Open with on a program) | Abrir com ▸ (Open with) right after Abrir (Open), on a program with the executable bit (ELF, AppImage, `.exe`) | on Linux that is where the Wine that runs a `.exe` is chosen; Open runs the file itself, after asking |
| Instalar (Install) on a font | copies the font (of a link, the font it leads to) to the fonts folder of the user | no administrator rights needed |
| Visualizar (Preview), default row of a font | Abrir (Open) | same action |
| Abrir local do arquivo (Open file location) on a .lnk | on a symbolic link | shows the target, selected, in its folder; the place is looked up when the row is clicked, away from the interface |

## Omitted

| Windows row | Why |
|---|---|
| Enviar para o Meu Telefone | Windows Phone Link |
| 7-Zip | program installed on the measured machine |
| Perguntar ao Copilot | Copilot |
| Ações de IA | Windows AI service |
| Edite com o Clipchamp | Windows app: the programs of this system are under Open with |
| Editar com o Paint | Windows app: the programs of this system are under Open with |
| Editar com o Visualizador de Fotos | Windows app: the programs of this system are under Open with |
| Adicione à fila de reprodução do Reprodutor Multimídia | Windows app: the programs of this system are under Open with |
| Toque com o Reprodutor Multimídia | Windows app: the programs of this system are under Open with |
| Editar | the same as Edit in the text editor |
| Imprimir | no print command that is safe for any file (lp would send it straight to the queue) |
| Verificar com o Microsoft Defender… | Windows antivirus |
| Conceder acesso a | Windows file sharing |
| Compartilhar | in the classic menu: the same destinations as Send to, right below |
| Restaurar versões anteriores | Windows volume shadow copies |
| Incluir na biblioteca | Windows libraries |
| Fixar em Iniciar | Windows Start menu |
| Fixar na barra de tarefas | Windows task bar |
| Transmitir para Dispositivo | Windows media streaming |
| Abrir em novo processo | one process serves every window |
| Abrir janela do PowerShell aqui | Open in Terminal is the equivalent |
| Personalizar esta pasta… | Windows folder templates |
| Executar como administrador | would run an arbitrary file as root |
| Solucionar problemas de compatibilidade | Windows compatibility layer |
| Executar com o PowerShell | Open already runs a script, after asking |
| Gravar imagem do disco | writes over a disk: left to the disk tool, under Open with |
| Instalar para todos os usuários | needs administrator rights |
| Salvar pesquisa | Windows saved searches (.search-ms) |
| Mapear unidade de rede… | drive letters |
| Desconectar unidade de rede… | drive letters |

Only in some places:

| Windows row | Where | Why |
|---|---|---|
| Abrir em nova guia | folder/zip, folder/7z | Windows opens an archive as a folder; here it is a file |
| Abrir em nova janela | folder/zip, folder/7z | Windows opens an archive as a folder; here it is a file |
| Compartilhar com | folder/lnk-folder | a link to a folder is a folder here, and folders have no Share |
| Compartilhar | folder/lnk-folder | a link to a folder is a folder here, and folders have no Share |
| Definir como fundo da área de trabalho | folder/2-jpg | one picture at a time: there is no slide show to set |
| Agrupar por | folder/background, folder/background/clipboard, readonly/background, network/background, search/background, trash/background | the folder model does not group |
| Desfazer Excluir | readonly/background, search/background, home/background, computer/background, trash/background | state of the measured machine: something had just been deleted (the row exists here too, tests/undo) |
| Propriedades | computer/background | Windows opens its system page; This PC has no properties window here |
| Compartilhar com | trash/txt, trash/jpg, trash/folder, trash/2-diff | an item of the Recycle Bin has nowhere to go but back |
| Compactar para… | trash/txt, trash/jpg, trash/folder, trash/2-diff | an item of the Recycle Bin has nowhere to go but back |
| Compactar para… | pane/Downloads | the pane offers it in the classic menu (Send to > Compressed folder) |
| Fixar no Acesso rápido | pane/Este Computador | only folders of the disk go to Quick access |
| Propriedades | pane/Este Computador | a virtual place has no properties window |
| Renomear | pane/Este Computador | name of a system object |
| Excluir | pane/Este Computador | system object |
| Mostrar bibliotecas | pane/background | the application has no libraries |

## Not measured

Nothing was invented for these; they keep the rows they had, or the rows of the closest measured kind.

- A computer inside the Network view (the reference showed none).
- A share of a really remote server (the server of the reference was the same machine).
- A folder in the Favorites of Home, and the Shared tab of Home.
- Submenus outside the common folder.
- On Home, files other than text: they have the rows of a text file.
