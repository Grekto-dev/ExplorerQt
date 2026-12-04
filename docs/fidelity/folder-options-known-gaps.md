# Folder Options — known gaps

- **"Abrir pastas em nova janela"** (Open folders in a new window) only applies to the activation of a folder item in the list (click/Enter/double-click).
  The **Abrir** (Open) item of the context menu, the address bar, the side pane and **Abrir em nova aba** (Open in new tab) do not follow the option
  (the context menu's decision comes from the legacy libfm-qt path, outside this window's ownership). The button's tooltip says so.
- If saving fails (config not writable), the choices already apply for the session, but the window stays "dirty":
  it shows the error, **Aplicar** (Apply) stays enabled and OK does not close until saving works. **Cancelar** (Cancel) does not undo what is already in memory.
- `Application::updateDesktopsFromSettings(false)` is called when thumbnails/click behavior change (same hook as the legacy action),
  but in this version it is a stub with no desktop manager.
