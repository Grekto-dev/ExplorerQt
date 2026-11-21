# Alvos do inventário de ícones clean room (F1–F6)

Gerado a partir de `icons/clean/mapping.json` (campo `family`); cada nome é um alvo a redesenhar à mão a partir de
capturas da VM (`docs/fidelity/icon-cleanroom-process.md`). `novo` = nome que o Fluent atual não tem; `(alias: …)` =
nomes freedesktop/usos que compartilham a mesma arte. Enquanto `file` estiver vazio no mapeamento, o nome cai no Fluent.

## F1 — Pastas

- `home` — places, colorido (alias: user-home)
- `desktop` — places, colorido (alias: user-desktop)
- `downloads` — places, colorido (alias: folder-download, folder-downloads)
- `documents` — places, colorido (alias: folder-documents)
- `pictures` — places, colorido (alias: folder-pictures)
- `music` — places, colorido (alias: folder-music)
- `videos` — places, colorido (alias: folder-videos)
- `onedrive` — places, colorido (alias: cloud)
- `shared-folder` — places, colorido (alias: folder-publicshare, public, folder-remote)
- `folder` — places, colorido (alias: inode-directory, folder-templates)
- `folder-open` — places, colorido (alias: folder-drag-accept, folder-visiting)
- `folder-empty` — places, colorido (alias: inode-directory-empty)
- `folder-with-items` — places, colorido, novo
- `folder-zip` — places, colorido, novo

## F2 — Arquivos

- `document-generic` — mimetypes, colorido (alias: text-x-generic, application-x-generic, application-x-zerosize)
- `text-document` — mimetypes, colorido (alias: text-plain, text-x-log, text-markdown)
- `document-word` — mimetypes, colorido (alias: x-office-document, application-msword, application-vnd.openxmlformats-officedocument.wordprocessingml.document, application-vnd.oasis.opendocument.text, application-rtf, text-rtf)
- `spreadsheet` — mimetypes, colorido (alias: x-office-spreadsheet, application-vnd.ms-excel, application-vnd.openxmlformats-officedocument.spreadsheetml.sheet, application-vnd.oasis.opendocument.spreadsheet)
- `presentation` — mimetypes, colorido (alias: x-office-presentation, application-vnd.ms-powerpoint, application-vnd.openxmlformats-officedocument.presentationml.presentation, application-vnd.oasis.opendocument.presentation)
- `pdf` — mimetypes, colorido (alias: application-pdf)
- `image` — mimetypes, colorido (alias: image-x-generic)
- `audio` — mimetypes, colorido (alias: audio-x-generic)
- `video` — mimetypes, colorido (alias: video-x-generic)
- `archive` — mimetypes, colorido (alias: application-zip, package-x-generic, application-x-compressed-tar, application-x-tar, application-x-7z-compressed, application-x-rar, application-gzip, application-x-xz, application-x-bzip, application-x-archive, application-x-cpio, application-vnd.rar)
- `code` — mimetypes, colorido (alias: text-x-script, text-x-python, text-x-csrc, text-x-c++src, text-x-chdr, text-x-java, text-html, text-css, text-x-sh, application-x-shellscript, application-javascript, application-json, application-xml, text-xml, text-x-generic-template)
- `executable` — mimetypes, colorido (alias: application-x-executable, application-x-sharedlib, application-x-ms-dos-executable, application-vnd.microsoft.portable-executable, application-x-msdownload, application-x-pie-executable, application-x-desktop)
- `csv` — mimetypes, colorido (alias: text-csv, text-tab-separated-values)
- `shortcut` — mimetypes, colorido (alias: inode-symlink, emblem-symbolic-link, application-x-shortcut, text-x-uri)
- `font` — mimetypes, colorido (alias: font-x-generic, application-x-font-ttf, application-x-font-otf, font-ttf, font-otf, font-woff, font-woff2, application-font-woff)
- `database` — mimetypes, colorido (alias: application-x-sqlite3, application-vnd.sqlite3, application-sql, x-office-database, application-vnd.oasis.opendocument.database)
- `disk-image` — mimetypes, colorido (alias: application-x-cd-image, application-x-iso9660-image, application-vnd.efi.iso, application-x-raw-disk-image, application-x-apple-diskimage, application-x-qemu-disk, application-x-virtualbox-vdi)
- `unknown` — mimetypes, colorido (alias: application-octet-stream, application-x-unknown)
- `file-unknown` — mimetypes, colorido, novo
- `file-lnk-overlay` — status, colorido, novo

## F3 — Unidades e locais

- `computer` — places, colorido (alias: computer-laptop)
- `drive` — places, colorido (alias: drive-harddisk, drive-fixed)
- `usb` — places, colorido (alias: drive-removable-media, media-removable, drive-removable)
- `optical-drive` — places, colorido (alias: drive-optical, media-optical)
- `network` — places, colorido (alias: network-workgroup, network-server, folder-network)
- `trash` — places, colorido (alias: user-trash, user-trash-full)
- `drive-system` — places, colorido, novo
- `drive-network` — places, colorido, novo
- `drive-network-disconnected` — places, colorido, novo
- `recycle-bin-empty` — places, colorido, novo
- `recycle-bin-full` — places, colorido, novo

## F4 — Barra de comandos

- `plus` — actions, monocromático
- `new` — actions, monocromático
- `cut` — actions, monocromático
- `copy` — actions, monocromático
- `paste` — actions, monocromático
- `rename` — actions, monocromático
- `share` — actions, monocromático
- `delete` — actions, monocromático
- `sort` — actions, monocromático
- `view` — actions, monocromático
- `more` — actions, monocromático
- `properties` — actions, monocromático
- `open` — actions, monocromático
- `sort-asc` — actions, monocromático
- `sort-desc` — actions, monocromático
- `filter` — actions, monocromático
- `new-folder` — actions, monocromático
- `link` — actions, monocromático
- `see-more` — actions, monocromático
- `select-all` — actions, monocromático, novo
- `select-none` — actions, monocromático, novo
- `invert-selection` — actions, monocromático, novo
- `view-details` — actions, monocromático, novo
- `view-list` — actions, monocromático, novo
- `view-tiles` — actions, monocromático, novo
- `view-content` — actions, monocromático, novo
- `view-large-icons` — actions, monocromático, novo
- `view-medium-icons` — actions, monocromático, novo
- `view-small-icons` — actions, monocromático, novo
- `compress-to-zip` — actions, monocromático, novo
- `extract-all` — actions, monocromático, novo

## F5 — Navegação e moldura da janela

- `back` — actions, monocromático
- `forward` — actions, monocromático
- `up` — actions, monocromático
- `refresh` — actions, monocromático
- `search` — actions, monocromático
- `tab-close` — actions, monocromático
- `tab-new` — actions, monocromático
- `chevron-right` — actions, monocromático (alias: breadcrumb-separator, submenu-arrow)
- `chevron-left` — actions, monocromático
- `chevron-down` — actions, monocromático
- `chevron-up` — actions, monocromático
- `expand` — actions, monocromático
- `collapse` — actions, monocromático
- `minimize` — actions, monocromático (alias: window-minimize)
- `maximize` — actions, monocromático (alias: window-maximize)
- `restore` — actions, monocromático (alias: window-restore)
- `close` — actions, monocromático (alias: window-close)
- `panel-nav` — actions, monocromático
- `panel-details` — actions, monocromático
- `panel-preview` — actions, monocromático
- `favorites` — places, colorido (alias: bookmark-new, starred, emblem-favorite)
- `check` — actions, monocromático, novo
- `pin` — actions, monocromático, novo
- `unpin` — actions, monocromático, novo
- `search-clear` — actions, monocromático, novo
- `stop` — actions, monocromático, novo
- `history` — actions, monocromático, novo

## F6 — Menus de contexto

- `radio-bullet` — actions, monocromático, novo
- `open-with` — actions, monocromático, novo
- `send-to` — actions, monocromático, novo
- `open-in-new-window` — actions, monocromático, novo
- `copy-as-path` — actions, monocromático, novo
- `give-access-to` — actions, monocromático, novo
