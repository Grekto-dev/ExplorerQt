# Translations

* `pcmanfm-qt_<code>.ts` — one Qt Linguist catalogue per language (56). The app's own strings are written in Portuguese (pt-BR) in the source; `en`, `en_GB` and `pt_BR` are kept
  with `tools/i18n/en_catalog.py` (+ `fill_en.py`, `ts_merge_new.py`, `add_pt_entries.py`). The other 53 languages (52 with translations; `arn` has none yet) are machine translations applied by
  `tools/i18n/apply_translations.py`; see `docs/i18n-translations.md` (status, confidence per language) and `docs/fidelity/i18n-l7.md` (decisions, how to regenerate).
* English is the default language; it is changed in Preferences > Idioma (Language) (`[UI] Language=` in settings.conf, or `EXPLORERQT_LANG` for tests and support).
* Do not edit the `.ts` by hand: regenerate them with the tools, then `xmllint --noout` them. `tools/i18n/ts_drop_contexts.py` cuts the contexts of a class or `.ui` that left the source for good (all catalogues, byte for byte otherwise; it refuses a context the source still names).
* `*.desktop.yaml` are the launcher's names/comments, unrelated to the interface language.
* A message whose source text was reworded for good (the old one must never come back from a re-run of the apply tool) is listed in `tools/i18n/superseded.json`; `apply_translations.py` skips it in every batch. `tools/i18n/ts_drop_messages.py` removes single dead messages from the catalogues (deletions only), `tools/i18n/unpack_batch.py` turns a batch kept in `tools/i18n/batches/` into a todo directory (batch 8 = the interface texts without Windows/Microsoft names, `docs/fidelity/brand-text.md`).
