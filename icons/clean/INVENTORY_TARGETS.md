# Alvos do inventário de ícones clean room (F1–F6)

Gerado por `tools/icons/inventory_targets.py` a partir de `icons/clean/mapping.json` (campos `family`, `file`, `colored`,
`aliases`) — não editar à mão; `inventory_targets.py --check` (teste `clean-merged`) falha se estiver desatualizado.
Cada nome é um alvo desenhado à mão a partir de capturas da VM (`docs/fidelity/icon-cleanroom-process.md`).
`arte limpa` = `file` definido (com as variantes `@N` listadas); `sem arte` = ainda cai no Fluent (ou, sem Fluent, fica
desconhecido); `novo` = nome que o Fluent do app não tem; `(alias: …)` = nomes freedesktop/usos que compartilham a mesma arte.

## F1 — Pastas

- `home` — places, colorido, arte limpa @16 (alias: user-home)
- `desktop` — places, colorido, arte limpa @16 (alias: user-desktop)
- `downloads` — places, colorido, arte limpa @16 (alias: folder-download, folder-downloads)
- `documents` — places, colorido, arte limpa @16 (alias: folder-documents)
- `pictures` — places, colorido, arte limpa @16 (alias: folder-pictures)
- `music` — places, colorido, arte limpa @16 (alias: folder-music)
- `videos` — places, colorido, arte limpa @16 (alias: folder-videos)
- `onedrive` — places, colorido, sem arte (alias: cloud)
- `shared-folder` — places, colorido, arte limpa @16 @32 @48 (alias: folder-publicshare, folder-remote, public)
- `folder` — places, colorido, arte limpa @16 @32 @48 (alias: folder-templates, inode-directory)
- `folder-open` — places, colorido, arte limpa @16 @32 @48 (alias: folder-drag-accept, folder-visiting)
- `folder-empty` — places, colorido, arte limpa @16 @32 @48 (alias: inode-directory-empty)
- `folder-with-items` — places, colorido, novo, arte limpa @16 @32 @48
- `folder-zip` — places, colorido, novo, arte limpa @16 @32 @48
- `folder-hidden` — actions, colorido, novo, arte limpa @16 @32 @48
- `folder-contacts` — actions, colorido, novo, arte limpa @16 @32 @48 (alias: folder-contact)
- `folder-saved-games` — actions, colorido, novo, arte limpa @16 @32 @48 (alias: folder-games)
- `folder-links` — actions, colorido, novo, arte limpa @16 @32 @48
- `folder-searches` — actions, colorido, novo, arte limpa @16 @32 @48 (alias: folder-saved-searches)
- `library-documents` — actions, colorido, novo, arte limpa @48
- `library-pictures` — actions, colorido, novo, arte limpa @48
- `library-music` — actions, colorido, novo, arte limpa @48
- `library-videos` — actions, colorido, novo, arte limpa @48

## F2 — Arquivos

- `document-generic` — mimetypes, colorido, arte limpa @16 @32 (alias: application-x-generic, application-x-zerosize, text-x-generic)
- `text-document` — mimetypes, colorido, arte limpa @16 @32 (alias: text-markdown, text-plain, text-x-log)
- `document-word` — mimetypes, colorido, arte limpa @16 @32 (alias: application-msword, application-rtf, application-vnd.oasis.opendocument.text, application-vnd.openxmlformats-officedocument.wordprocessingml.document, text-rtf, x-office-document)
- `spreadsheet` — mimetypes, colorido, arte limpa @16 @32 (alias: application-vnd.ms-excel, application-vnd.oasis.opendocument.spreadsheet, application-vnd.openxmlformats-officedocument.spreadsheetml.sheet, x-office-spreadsheet)
- `presentation` — mimetypes, colorido, arte limpa @16 @32 (alias: application-vnd.ms-powerpoint, application-vnd.oasis.opendocument.presentation, application-vnd.openxmlformats-officedocument.presentationml.presentation, x-office-presentation)
- `pdf` — mimetypes, colorido, arte limpa @16 @32 (alias: application-pdf)
- `image` — mimetypes, colorido, arte limpa @16 @32 (alias: image-x-generic)
- `audio` — mimetypes, colorido, arte limpa @16 @32 (alias: audio-x-generic)
- `video` — mimetypes, colorido, arte limpa @16 @32 (alias: video-x-generic)
- `archive` — mimetypes, colorido, arte limpa @16 @32 (alias: application-gzip, application-vnd.rar, application-x-7z-compressed, application-x-archive, application-x-bzip, application-x-compressed-tar, application-x-cpio, application-x-rar, application-x-tar, application-x-xz, application-zip, package-x-generic)
- `code` — mimetypes, colorido, arte limpa @16 @32 (alias: application-javascript, application-json, application-x-shellscript, application-xml, text-css, text-html, text-x-c++src, text-x-chdr, text-x-csrc, text-x-generic-template, text-x-java, text-x-python, text-x-script, text-x-sh, text-xml)
- `executable` — mimetypes, colorido, arte limpa @16 @32 (alias: application-vnd.microsoft.portable-executable, application-x-desktop, application-x-executable, application-x-ms-dos-executable, application-x-msdownload, application-x-pie-executable, application-x-sharedlib)
- `csv` — mimetypes, colorido, arte limpa @16 @32 (alias: text-csv, text-tab-separated-values)
- `shortcut` — mimetypes, colorido, arte limpa @16 @32 (alias: application-x-shortcut, emblem-symbolic-link, inode-symlink, text-x-uri)
- `font` — mimetypes, colorido, arte limpa @16 @32 (alias: application-font-woff, application-x-font-otf, application-x-font-ttf, font-otf, font-ttf, font-woff, font-woff2, font-x-generic)
- `database` — mimetypes, colorido, arte limpa @16 @32 (alias: application-sql, application-vnd.oasis.opendocument.database, application-vnd.sqlite3, application-x-sqlite3, x-office-database)
- `disk-image` — mimetypes, colorido, arte limpa @16 @32 (alias: application-vnd.efi.iso, application-x-apple-diskimage, application-x-cd-image, application-x-iso9660-image, application-x-qemu-disk, application-x-raw-disk-image, application-x-virtualbox-vdi)
- `unknown` — mimetypes, colorido, arte limpa @16 @32 (alias: application-octet-stream, application-x-unknown)
- `file-unknown` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-lnk-overlay` — status, colorido, novo, arte limpa @16 @32
- `file-bat` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-config` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-css` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-dll` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-hidden` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-msi` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-ps1` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-url` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-web` — mimetypes, colorido, novo, arte limpa @16 @32
- `file-zero` — mimetypes, colorido, novo, arte limpa @16 @32

## F3 — Unidades e locais

- `computer` — places, colorido, arte limpa @16 (alias: computer-laptop)
- `drive` — places, colorido, arte limpa @16 (alias: drive-fixed, drive-harddisk)
- `usb` — places, colorido, sem arte (alias: drive-removable-media, media-removable, drive-removable)
- `optical-drive` — places, colorido, arte limpa @16 (alias: drive-optical, media-optical)
- `network` — places, colorido, arte limpa @16 (alias: folder-network, network-server, network-workgroup)
- `trash` — places, colorido, arte limpa @16 (alias: user-trash)
- `drive-system` — places, colorido, novo, arte limpa @16
- `drive-network` — places, colorido, novo, arte limpa @16
- `drive-network-disconnected` — places, colorido, novo, arte limpa @16
- `recycle-bin-empty` — places, colorido, novo, arte limpa @16
- `recycle-bin-full` — places, colorido, novo, arte limpa @16 (alias: user-trash-full)

## F4 — Barra de comandos

- `new` — actions, colorido, arte limpa
- `cut` — actions, colorido, arte limpa
- `copy` — actions, colorido, arte limpa
- `paste` — actions, colorido, arte limpa
- `rename` — actions, colorido, arte limpa
- `share` — actions, colorido, arte limpa
- `delete` — actions, monocromático, arte limpa
- `sort` — actions, colorido, arte limpa
- `view` — actions, monocromático, arte limpa
- `properties` — actions, monocromático, arte limpa
- `open` — actions, monocromático, sem arte
- `panel-details` — actions, colorido, arte limpa
- `sort-asc` — actions, monocromático, arte limpa
- `sort-desc` — actions, monocromático, arte limpa
- `filter` — actions, monocromático, sem arte
- `new-folder` — actions, monocromático, sem arte
- `link` — actions, monocromático, sem arte
- `select-all` — actions, colorido, novo, arte limpa
- `select-none` — actions, monocromático, novo, arte limpa
- `invert-selection` — actions, colorido, novo, arte limpa
- `view-details` — actions, monocromático, novo, arte limpa
- `view-list` — actions, monocromático, novo, arte limpa
- `view-tiles` — actions, monocromático, novo, arte limpa
- `view-content` — actions, monocromático, novo, arte limpa
- `view-large-icons` — actions, monocromático, novo, arte limpa
- `view-medium-icons` — actions, monocromático, novo, arte limpa
- `view-small-icons` — actions, monocromático, novo, arte limpa
- `compress-to-zip` — actions, colorido, novo, arte limpa
- `extract-all` — actions, colorido, novo, arte limpa

## F5 — Navegação e moldura da janela

- `back` — actions, monocromático, arte limpa
- `forward` — actions, monocromático, arte limpa
- `up` — actions, monocromático, arte limpa
- `refresh` — actions, monocromático, arte limpa
- `search` — actions, monocromático, arte limpa
- `plus` — actions, monocromático, arte limpa
- `more` — actions, monocromático, arte limpa
- `tab-close` — actions, monocromático, arte limpa
- `tab-new` — actions, monocromático, arte limpa
- `chevron-right` — actions, monocromático, arte limpa (alias: breadcrumb-separator, submenu-arrow)
- `chevron-left` — actions, monocromático, arte limpa
- `chevron-down` — actions, monocromático, arte limpa
- `chevron-up` — actions, monocromático, arte limpa
- `expand` — actions, monocromático, arte limpa
- `collapse` — actions, monocromático, arte limpa
- `minimize` — actions, monocromático, arte limpa (alias: window-minimize)
- `maximize` — actions, monocromático, arte limpa (alias: window-maximize)
- `restore` — actions, monocromático, arte limpa (alias: window-restore)
- `close` — actions, monocromático, arte limpa (alias: window-close)
- `panel-nav` — actions, colorido, arte limpa
- `panel-preview` — actions, colorido, arte limpa
- `see-more` — actions, monocromático, arte limpa
- `favorites` — places, colorido, arte limpa @16 @32 @48 (alias: bookmark-new, emblem-favorite, starred)
- `check` — actions, monocromático, novo, arte limpa
- `pin` — actions, monocromático, novo, arte limpa
- `unpin` — actions, monocromático, novo, sem arte
- `search-clear` — actions, monocromático, novo, arte limpa
- `stop` — actions, monocromático, novo, sem arte
- `history` — actions, monocromático, novo, sem arte
- `checkbox-unchecked` — actions, colorido, novo, arte limpa
- `checkbox-checked` — actions, colorido, novo, arte limpa
- `header-sort-asc` — actions, monocromático, novo, arte limpa
- `header-sort-desc` — actions, monocromático, novo, arte limpa
- `tree-expand` — actions, monocromático, novo, arte limpa
- `pin-nav` — actions, monocromático, novo, arte limpa
- `addressbar-home` — actions, monocromático, novo, arte limpa
- `addressbar-gallery` — actions, monocromático, novo, arte limpa
- `addressbar-computer` — actions, monocromático, novo, arte limpa
- `addressbar-network` — actions, monocromático, novo, arte limpa

## F6 — Menus de contexto

- `radio-bullet` — actions, monocromático, novo, arte limpa
- `open-with` — actions, colorido, novo, arte limpa
- `send-to` — actions, monocromático, novo, sem arte
- `open-in-new-window` — actions, colorido, novo, arte limpa
- `copy-as-path` — actions, colorido, novo, arte limpa
- `give-access-to` — actions, monocromático, novo, sem arte
- `open-in-new-tab` — actions, colorido, novo, arte limpa
- `show-more-options` — actions, colorido, novo, arte limpa
- `pin-to-quick-access` — actions, colorido, novo, arte limpa (alias: pin-to-start)
- `send-to-phone` — actions, colorido, novo, arte limpa
- `open-file-location` — actions, monocromático, novo, arte limpa
- `add-to-favorites` — actions, colorido, novo, arte limpa
- `ai-actions` — actions, colorido, novo, arte limpa
- `set-as-wallpaper` — actions, colorido, novo, arte limpa
- `rotate-right` — actions, colorido, novo, arte limpa
- `rotate-left` — actions, colorido, novo, arte limpa
- `group-by` — actions, colorido, novo, arte limpa
- `view-extra-large-icons` — actions, monocromático, novo, arte limpa
- `menu-view-large-icons` — actions, monocromático, novo, arte limpa
- `menu-view-details` — actions, monocromático, novo, arte limpa
- `view-compact` — actions, colorido, novo, arte limpa
- `show-item-checkboxes` — actions, colorido, novo, arte limpa
- `show-file-extensions` — actions, colorido, novo, arte limpa
- `show-hidden-items` — actions, monocromático, novo, arte limpa
- `settings` — actions, colorido, novo, arte limpa
- `menu-check` — actions, monocromático, novo, arte limpa
- `menu-chevron-right` — actions, monocromático, novo, arte limpa
- `recycle-restore-all` — actions, colorido, novo, arte limpa
- `recycle-restore-selected` — actions, colorido, novo, arte limpa
- `eject` — actions, colorido, novo, arte limpa
- `recycle-empty` — actions, monocromático, novo, arte limpa
- `terminal` — actions, colorido, novo, arte limpa
- `dialog-warning` — status, colorido, novo, arte limpa
- `dialog-file-delete` — status, colorido, novo, arte limpa
