# Ícones SVG "clean room" inspirados no Explorer do Windows 11 (fase 7)

Objetivo: um conjunto próprio de ícones SVG, desenhados à mão, visualmente muito próximos aos que o Explorer do
Windows 11 mostra, para substituir (com o Fluent MIT como reserva) os ícones do app.

## Regras do processo (obrigatórias)

1. **Fonte de referência = só o que aparece na tela da VM.** Capturas de tela (`virsh screenshot`), em escala 100% e
   em escala ampliada (DPI alto). Nenhum arquivo do Windows é lido, copiado ou convertido: nem `imageres.dll`,
   `shell32.dll`, `SegoeIcons`/Segoe Fluent Icons, pacotes de ícones, `.ico`/`.png` do sistema, nem ferramentas de
   extração de ícones.
2. **Proibido traçado automático** do bitmap de referência (potrace, autotrace, vtracer, Inkscape "Trace Bitmap",
   img2svg, redes de vetorização). Cada SVG é desenhado manualmente com primitivas e caminhos escritos por nós.
3. **As capturas não entram no repositório.** Ficam em `.state/p7/ref/` (ignorado pelo Git). No repositório vão só
   os SVG, o manifesto de proveniência (`icons/clean/provenance.json`: id, família, sha256 da captura usada, método,
   autor/agente, data) e as medições numéricas.
4. **Comparação** por render do SVG em vários tamanhos contra o recorte da referência (métricas e folhas lado a lado);
   a semelhança é medida, não declarada.
5. **Sem cópia de outros conjuntos**: o Fluent UI System Icons (MIT) continua só como reserva para nomes que ainda não
   foram redesenhados e não é fonte de caminhos para os ícones novos.
6. **Cores** medidas por amostragem de pixels da captura (valores numéricos), nos temas claro e escuro quando o
   Windows muda a cor.
7. SVG limpo: sem `<image>`, sem texto/fontes, sem `href` externo, sem scripts/estilos externos, sem metadados de
   editor; formas, `path`, gradientes lineares/radiais e `clipPath` internos apenas.

## Risco legal registrado

Um desenho independente protege contra cópia de arquivos, mas **não** impede que um ícone muito parecido com a arte da
Microsoft seja considerado derivado ou confundível. Este conjunto é um experimento de fidelidade visual. Não publicar
uma versão (release/.deb) contendo estes ícones sem decisão explícita do dono do projeto, e manter o Fluent (MIT) como
tema padrão alternativo.
