#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rewrite the <source> key of existing .ts messages, keeping every translation.

Wave 6 changed the source text of some tr() calls and .ui strings from the upstream English to Portuguese (the app's
source language). The ~55 translated catalogues keyed on the English text stopped matching. This tool rewrites the key of
each (context, old source) to the new source, in place and byte-for-byte otherwise (the files are text-edited, not
re-serialised), so the translations match again.

  ts_rekey.py [--en-from-old] translations/pcmanfm-qt_*.ts

Per catalogue kind:
  * pt_BR  : the message is REMOVED (the Portuguese source is already the Portuguese text; the old translation was the
             English->Portuguese one the wave replaced).
  * en, en_GB : only the key changes (the English text is written by fill_en.py, from en_catalog.py).
  * others : only the key changes; the translation stays.
Idempotent: re-running changes nothing.
"""
import re
import sys
from xml.sax.saxutils import escape

# (context, old English source, new Portuguese source): the exact diff of 0c65129 (main-win.ui and view.cpp).
REKEY = [
    ("MainWindow", "Show &Hidden", "&Itens ocultos"),
    ("MainWindow", "&Ascending", "&Crescente"),
    ("MainWindow", "&Descending", "&Decrescente"),
    ("MainWindow", "&By File Name", "&Nome"),
    ("MainWindow", "By &Modification Time", "Data de &modificação"),
    ("MainWindow", "By C&reation Time", "Data de c&riação"),
    ("MainWindow", "By Deletio&n Time", "Hora da e&xclusão"),
    ("MainWindow", "By File &Type", "&Tipo"),
    ("MainWindow", "By &Owner", "&Proprietário"),
    ("MainWindow", "By &Group", "&Grupo"),
    ("MainWindow", "&Folder First", "Pastas pr&imeiro"),
    ("MainWindow", "&Hidden Last", "&Ocultos por último"),
    ("MainWindow", "&Case Sensitive", "Diferenciar mai&úsculas e minúsculas"),
    ("MainWindow", "By File &Size", "Ta&manho"),
    ("MainWindow", "Open &Terminal", "Abrir no &Terminal"),
    ("MainWindow", "Show Thumb&nails", "Mi&niaturas"),
    ("MainWindow", "Show Thumbnails", "Miniaturas"),
    ("PCManFM::View", "Open in New T&ab", "Abrir em nova &guia"),
    ("PCManFM::View", "Open in New Win&dow", "Abrir em nova &janela"),
    ("PCManFM::View", "Open in Termina&l", "Abrir no &Terminal"),
    # Later, the mnemonic letters of the sort menu and of the classic context menus were made unique (1077487): the sources changed
    # again. Chained after the steps above, so a catalogue at either stage ends on the current source.
    ("MainWindow", "Ta&manho", "Tam&anho"),
    ("MainWindow", "Diferenciar mai&úsculas e minúsculas", "Di&ferenciar maiúsculas e minúsculas"),
    ("QObject", "Rec&ortar", "R&ecortar"),
    ("QObject", "&Desafixar do Acesso rápido", "De&safixar do Acesso rápido"),
    ("QObject", "Editar no editor de &texto", "Editar no e&ditor de texto"),
    ("QObject", "Mostrar arquivos o&cultos", "Mostrar arq&uivos ocultos"),
    ("QObject", "Selecionar &tudo", "&Selecionar tudo"),
    # w41 (brand-text): the interface no longer calls the user's system "Windows" nor cites Microsoft products (docs/fidelity/brand-text.md). The
    # translations of the 53 languages are replaced afterwards by apply_translations.py (batch 8); en/en_GB by fill_en.py.
    ("ExplorerAboutDialog", "Gerenciador de arquivos nativo para Linux com a interface do Explorador de Arquivos do Windows 11, construído em Qt Widgets.", "Gerenciador de arquivos nativo para Linux, com interface moderna, construído em Qt Widgets."),
    ("ExplorerFolderOptions", "Abrir Explorador de Arquivos para:", "Abrir o gerenciador de arquivos em:"),
    ("ExplorerFolderOptions", "Abrir Explorador de Arquivos para", "Abrir o gerenciador de arquivos em"),
    ("ExplorerFolderOptions", "As páginas Início e Meu Computador do Windows não são opções de inicialização deste aplicativo.", "As páginas Início e Este Computador não são opções de inicialização deste aplicativo."),
    ("ExplorerFolderOptions", "OneDrive e recomendações da conta Microsoft não estão disponíveis.", "Recomendações de nuvem e de conta online não estão disponíveis."),
    ("ExplorerFolderOptions", "Usar menus de contexto clássicos\n(estilo Windows 10)", "Usar menus de contexto clássicos\n(sem a barra de ações)"),
    ("ExplorerFolderOptions", "Abre direto o menu clássico ao clicar com o botão direito, em vez do menu do Windows 11. Vale para todas as janelas abertas.", "Abre direto o menu clássico ao clicar com o botão direito, em vez do menu com a barra de ações. Vale para todas as janelas abertas."),
    ("ExplorerFolderOptions", "A opção depende da integração com NTFS do Windows.", "A opção depende de recursos do NTFS que este aplicativo não integra."),
    ("ExplorerFolderOptions", "OneDrive e outros provedores de nuvem do Windows não estão integrados.", "Provedores de armazenamento em nuvem não estão integrados."),
    ("ExplorerFolderOptions", "A proteção de arquivos do sistema Windows não é configurada aqui.", "A proteção de arquivos do sistema não é configurada aqui."),
    ("ExplorerFolderOptions", "Mostrar bibliotecas do Windows", "Mostrar bibliotecas"),
    ("ExplorerFolderOptions", "As bibliotecas do Windows não estão disponíveis.", "As bibliotecas não estão disponíveis."),
    ("ExplorerFolderOptions", "Usar o índice do Windows Search", "Usar o índice de pesquisa do sistema"),
    ("ExplorerFolderOptions", "O aplicativo não usa Windows Search nem o indexador do Windows.", "O aplicativo não usa um indexador de pesquisa do sistema."),
    ("ExplorerFolderOptions", "Pesquisar com Cortana e OneDrive", "Pesquisar com assistente virtual e nuvem"),
    ("ExplorerFolderOptions", "A busca não usa Cortana, OneDrive ou serviços de conta na nuvem.", "A busca não usa assistentes virtuais nem serviços de conta na nuvem."),
    ("PCManFM::ExplorerHomePage", "Explorador de Arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui.", "O gerenciador de arquivos precisa de permissão para mostrar seus arquivos usados recentemente aqui."),
    ("PCManFM::ExplorerNetErrors", "Explorador de Arquivos", "Gerenciador de Arquivos"),
    ("PCManFM::ExplorerNetErrors", "O Windows não pode localizar '%1'. Verifique a ortografia e tente novamente.", "O sistema não pode localizar '%1'. Verifique a ortografia e tente novamente."),
    ("PCManFM::ExplorerNetErrors", "O Windows não pode acessar %1", "O sistema não pode acessar %1"),
    ("PCManFM::ExplorerNetErrors", "O Windows não pode acessar '%1'.", "O sistema não pode acessar '%1'."),
    ("PCManFM::PreferencesDialog", "Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em \"Não\". Ligado: ficam em \"Sim\", como no Windows. Esc, o X e Alt+F4 sempre respondem \"Não\".", "Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em \"Não\". Ligado: ficam em \"Sim\". Esc, o X e Alt+F4 sempre respondem \"Não\"."),
    ("PCManFM::ExplorerHomeFilter", "Word", "Documentos"),
    ("PCManFM::ExplorerHomeFilter", "Excel", "Planilhas"),
    ("PCManFM::ExplorerHomeFilter", "PowerPoint", "Apresentações"),
    # w54: the first line of the two pkexec scripts is English (the default language of the app); the confirmation boxes quote it. The 49 translations are
    # replaced afterwards by apply_translations.py (batch 14); en/en_GB by fill_en.py.
    ("PCManFM::ExplorerPortalPage", "O ExplorerQt vai pedir a senha de administrador na janela do sistema e gravar estes dois arquivos em /usr/share. São arquivos de texto inertes: não ligam nada sozinhos. Para usar o diálogo do ExplorerQt nos outros aplicativos você ainda precisa clicar em Ativar. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: instalar arquivos do portal\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Instalar aqui, no ExplorerQt.", "O ExplorerQt vai pedir a senha de administrador na janela do sistema e gravar estes dois arquivos em /usr/share. São arquivos de texto inertes: não ligam nada sozinhos. Para usar o diálogo do ExplorerQt nos outros aplicativos você ainda precisa clicar em Ativar. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: install the portal files\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Instalar aqui, no ExplorerQt."),
    ("PCManFM::ExplorerPortalPage", "O ExplorerQt vai pedir a senha de administrador na janela do sistema e apagar os arquivos do sistema do ExplorerQt que estão em /usr/share. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: remover arquivos do portal\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Remover aqui, no ExplorerQt. A opção em si (portals.conf do usuário) não muda.", "O ExplorerQt vai pedir a senha de administrador na janela do sistema e apagar os arquivos do sistema do ExplorerQt que estão em /usr/share. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: remove the portal files\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Remover aqui, no ExplorerQt. A opção em si (portals.conf do usuário) não muda."),
]

MSG = re.compile(r"[ \t]*<message[^>]*>.*?</message>\n", re.S)


def lupdate_escape(text):
    """The way lupdate writes a <source>: xml escapes, plus &apos; and &quot;."""
    return escape(text).replace("'", "&apos;").replace('"', "&quot;")


def context_span(text, name):
    m = re.search(r"<context>\s*<name>%s</name>.*?</context>" % re.escape(escape(name)), text, re.S)
    return (m.start(), m.end()) if m else None


def kind_of(text):
    return re.search(r'<TS\b[^>]*?\slanguage="([^"]*)"', text).group(1)


def rekey(text):
    lang = kind_of(text)
    for ctx, old, new in REKEY:
        span = context_span(text, ctx)
        if not span:
            continue
        block = text[span[0]:span[1]]
        eos = {"<source>%s</source>" % escape(old), "<source>%s</source>" % lupdate_escape(old)}
        en = "<source>%s</source>" % lupdate_escape(new)
        out, pos = [], 0
        for m in MSG.finditer(block):
            msg = m.group(0)
            eo = next((e for e in eos if e in msg), None)
            if eo:
                if lang == "pt_BR":
                    msg = ""
                else:
                    msg = msg.replace(eo, en)
            out.append(block[pos:m.start()]); out.append(msg); pos = m.end()
        out.append(block[pos:])
        text = text[:span[0]] + "".join(out) + text[span[1]:]
    return text


def main(paths):
    changed = 0
    for p in paths:
        with open(p, encoding="utf-8") as f:
            text = f.read()
        new = rekey(text)
        if new != text:
            with open(p, "w", encoding="utf-8", newline="") as f:
                f.write(new)
            changed += 1
    print("rewrote %d of %d files" % (changed, len(paths)))


if __name__ == "__main__":
    main([a for a in sys.argv[1:] if not a.startswith("--")])
