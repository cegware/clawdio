"""
Lightweight, dependency-free i18n layer for the ClawdIO GUI.

Deliberately NOT built on Qt's Linguist toolchain (QTranslator + .ts/.qm
files): that requires external build tools (pylupdate6/lrelease) that may
not be installed on a contributor's machine or in CI, and compiled .qm
files are an extra artifact that's easy to forget to regenerate. Instead
this is a plain dict of {key: {"pt": ..., "en": ...}} plus a tiny
pyqtSignal-based registry, since every other widget in this codebase
already wires up signals/slots — it's the natural fit here too.

Usage:
    from gui import i18n
    label = QLabel(i18n.tr("nav.dashboard"))
    ...
    i18n.registry.language_changed.connect(self.retranslate_ui)

Keys are dotted/hierarchical and descriptive (English words), NOT the
Portuguese text itself, so English-reading contributors don't have to
puzzle over Portuguese key names later.
"""

from PyQt6.QtCore import QObject, pyqtSignal

DEFAULT_LANGUAGE = "pt"

# ----------------------------------------------------------------------
# STRINGS: every user-visible string in the app, keyed hierarchically.
# ----------------------------------------------------------------------
STRINGS = {
    # ---- App-wide / shared -------------------------------------------------
    "app.already_running.title": {"pt": "ClawdIO", "en": "ClawdIO"},
    "app.already_running.text": {
        "pt": "ClawdIO já está rodando.",
        "en": "ClawdIO is already running.",
    },

    # ---- Nav list ------------------------------------------------------
    "nav.dashboard": {"pt": "Dashboard", "en": "Dashboard"},
    "nav.gallery": {"pt": "Galeria", "en": "Gallery"},
    "nav.custom": {"pt": "Personalizado", "en": "Custom"},
    "nav.settings": {"pt": "Configurações", "en": "Settings"},

    # ---- Window title ----------------------------------------------------
    "window.title": {"pt": "ClawdIO", "en": "ClawdIO"},

    # ---- Dashboard page ------------------------------------------------
    "dashboard.mode_banner": {"pt": "Modo: {mode}", "en": "Mode: {mode}"},
    "dashboard.mode.automatic": {"pt": "Automático", "en": "Automatic"},
    "dashboard.mode.gallery": {"pt": "Galeria de Expressões", "en": "Expression Gallery"},
    "dashboard.mode.custom": {"pt": "Personalizado", "en": "Custom"},
    "dashboard.btn_automatic": {"pt": "Automático", "en": "Automatic"},
    "dashboard.btn_gallery": {"pt": "Galeria", "en": "Gallery"},
    "dashboard.btn_custom": {"pt": "Personalizado", "en": "Custom"},
    "dashboard.activity_label": {"pt": "Atividade: {act}", "en": "Activity: {act}"},
    "dashboard.gauge.session": {"pt": "Sessão (5h)", "en": "Session (5h)"},
    "dashboard.gauge.week": {"pt": "Semana (7d)", "en": "Week (7d)"},
    "dashboard.gauge.reset": {"pt": "Reset: {value}", "en": "Reset: {value}"},
    "dashboard.gauge.reset_now": {"pt": "agora", "en": "now"},
    "dashboard.gauge.reset_dash": {"pt": "-", "en": "-"},
    "dashboard.gauge.no_data": {"pt": "Sem dados", "en": "No data"},
    "dashboard.conn.http": {
        "pt": "Servidor: http://{ip}:{port}/api/status",
        "en": "Server: http://{ip}:{port}/api/status",
    },
    "dashboard.conn.udp": {
        "pt": "Descoberta UDP: porta {port}",
        "en": "UDP discovery: port {port}",
    },
    "dashboard.mascot.idle_label": {"pt": "Ocioso", "en": "Idle"},

    # ---- Gallery page ----------------------------------------------------
    "gallery.title": {"pt": "Galeria de Expressões", "en": "Expression Gallery"},
    "gallery.btn_automatic": {"pt": "Automático", "en": "Automatic"},
    "gallery.btn_automatic.tooltip": {
        "pt": "Destrava e volta ao Modo Automático",
        "en": "Unlocks and returns to Automatic Mode",
    },
    "gallery.send_button": {"pt": "Enviar", "en": "Send"},

    # ---- Custom page -------------------------------------------------------
    "custom.title": {"pt": "Modo Personalizado", "en": "Custom Mode"},
    "custom.fix_section": {
        "pt": "Fixar uma única expressão",
        "en": "Pin a single expression",
    },
    "custom.fix_button": {"pt": "Fixar", "en": "Pin"},
    "custom.loop_section": {
        "pt": "Montar um loop configurável",
        "en": "Build a configurable loop",
    },
    "custom.add_button": {"pt": "Adicionar >>", "en": "Add >>"},
    "custom.remove_button": {"pt": "<< Remover", "en": "<< Remove"},
    "custom.clear_button": {"pt": "Limpar", "en": "Clear"},
    "custom.interval_label": {
        "pt": "Intervalo (segundos):",
        "en": "Interval (seconds):",
    },
    "custom.interval_warning": {
        "pt": "Aviso: o dispositivo consulta o servidor a cada 2-5s (mais devagar "
              "dormindo) — intervalos menores podem pular expressões.",
        "en": "Warning: the device polls the server every 2-5s (slower while "
              "sleeping) — shorter intervals may skip expressions.",
    },
    "custom.start_loop_button": {"pt": "Iniciar loop", "en": "Start loop"},
    "custom.stop_loop_button": {"pt": "Parar loop", "en": "Stop loop"},
    "custom.unlock_button": {"pt": "Destravar", "en": "Unlock"},
    "custom.unlock_button.tooltip": {
        "pt": "Volta o controle para o firmware, sem iniciar o modo automático.",
        "en": "Returns control to the firmware, without starting automatic mode.",
    },
    "custom.empty_loop.title": {"pt": "Loop vazio", "en": "Empty loop"},
    "custom.empty_loop.text": {
        "pt": "Adicione ao menos uma expressão à sequência.",
        "en": "Add at least one expression to the sequence.",
    },

    # ---- Settings page ---------------------------------------------------
    "settings.title": {"pt": "Configurações", "en": "Settings"},
    "settings.language_label": {"pt": "Idioma:", "en": "Language:"},
    "settings.language.pt": {"pt": "Português", "en": "Português"},
    "settings.language.en": {"pt": "English", "en": "English"},
    "settings.port_label": {"pt": "Porta HTTP:", "en": "HTTP port:"},
    "settings.port_notice": {
        "pt": "Reinicie o ClawdIO para aplicar a nova porta.",
        "en": "Restart ClawdIO to apply the new port.",
    },
    "settings.poll_interval_label": {
        "pt": "Intervalo de consulta à API (segundos):",
        "en": "API polling interval (seconds):",
    },
    "settings.token_thresholds_title": {
        "pt": "Limites de uso de tokens",
        "en": "Token usage thresholds",
    },
    "settings.token_thresholds_help": {
        "pt": "Definem em que % de uso da sessão o mascote começa a avisar. "
              "Cada limite é ajustado automaticamente para não ultrapassar o próximo.",
        "en": "Control at what session usage % the mascot starts warning you. "
              "Each threshold auto-adjusts so it never overtakes the next one.",
    },
    "settings.token_warning_label": {
        "pt": "Aviso (Tokens Baixos) a partir de (%):",
        "en": "Warning (Low Tokens) from (%):",
    },
    "settings.token_low_label": {
        "pt": "Triste a partir de (%):",
        "en": "Sad from (%):",
    },
    "settings.token_critical_label": {
        "pt": "Acabando a partir de (%):",
        "en": "Ending from (%):",
    },
    "settings.autostart_label": {
        "pt": "Iniciar com o Windows",
        "en": "Start with Windows",
    },
    "settings.tray_label": {
        "pt": "Minimizar para a bandeja ao fechar",
        "en": "Minimize to tray on close",
    },
    "settings.about_title": {"pt": "Sobre", "en": "About"},
    "settings.about_text": {
        "pt": "ClawdIO é o painel de controle de um mascote de mesa (ESP32 + tela "
              "redonda) que reflete o uso do Claude Code em tempo real. Este app "
              "substitui o painel de terminal por uma interface gráfica, mas usa "
              "exatamente o mesmo motor por baixo: o mesmo servidor HTTP local, a "
              "mesma descoberta UDP e a mesma lógica de estado.",
        "en": "ClawdIO is the control panel for a desk mascot (ESP32 + round "
              "screen) that reflects Claude Code usage in real time. This app "
              "replaces the terminal dashboard with a graphical interface, but "
              "uses exactly the same engine underneath: the same local HTTP "
              "server, the same UDP discovery, and the same state logic.",
    },
    "settings.autostart_failed.title": {
        "pt": "Não foi possível alterar",
        "en": "Could not change setting",
    },
    "settings.autostart_failed.text": {
        "pt": "Não foi possível atualizar a entrada de inicialização automática "
              "do Windows no registro. Tente novamente ou execute o ClawdIO "
              "como administrador uma vez.",
        "en": "Could not update the Windows autostart entry in the registry. "
              "Try again or run ClawdIO as administrator once.",
    },

    # ---- Tray icon ---------------------------------------------------------
    "tray.tooltip.default": {"pt": "ClawdIO", "en": "ClawdIO"},
    "tray.tooltip.with_mode": {
        "pt": "ClawdIO — {mode}",
        "en": "ClawdIO — {mode}",
    },
    "tray.tooltip.with_mode_activity": {
        "pt": "ClawdIO — {mode} — {activity}",
        "en": "ClawdIO — {mode} — {activity}",
    },
    "tray.open": {"pt": "Abrir ClawdIO", "en": "Open ClawdIO"},
    "tray.mode_menu": {"pt": "Modo", "en": "Mode"},
    "tray.mode.automatic": {"pt": "Automático", "en": "Automatic"},
    "tray.mode.gallery": {"pt": "Galeria", "en": "Gallery"},
    "tray.mode.custom": {"pt": "Personalizado", "en": "Custom"},
    "tray.quit": {"pt": "Sair", "en": "Quit"},
    "tray.minimized_notice.title": {"pt": "ClawdIO", "en": "ClawdIO"},
    "tray.minimized_notice.text": {
        "pt": "ClawdIO continua rodando na bandeja.",
        "en": "ClawdIO keeps running in the tray.",
    },

    # ---- Expression labels (mirrors daemon/expressions.py's `label` field,
    # keyed by expression key; expressions.py itself is out of scope/unchanged) --
    "expr.boot": {"pt": "Inicializando (BOOT)", "en": "Booting (BOOT)"},
    "expr.wifi_setup": {"pt": "Configurar WiFi", "en": "Wi-Fi Setup"},
    "expr.connecting_wifi": {"pt": "Conectando WiFi", "en": "Connecting Wi-Fi"},
    "expr.wifi_failed": {"pt": "WiFi Falhou / Offline", "en": "Wi-Fi Failed / Offline"},
    "expr.idle": {"pt": "Ocioso (IDLE)", "en": "Idle (IDLE)"},
    "expr.thinking": {"pt": "Pensando", "en": "Thinking"},
    "expr.reading": {"pt": "Lendo", "en": "Reading"},
    "expr.working": {"pt": "Escrevendo / Trabalhando", "en": "Writing / Working"},
    "expr.compiling": {"pt": "Compilando", "en": "Compiling"},
    "expr.answer_finished": {"pt": "Resposta Pronta", "en": "Answer Ready"},
    "expr.low_tokens": {"pt": "Tokens Baixos (Aviso)", "en": "Low Tokens (Warning)"},
    "expr.sad": {"pt": "Triste (Tokens Baixos)", "en": "Sad (Low Tokens)"},
    "expr.ending": {"pt": "Acabando os Tokens", "en": "Running Out of Tokens"},
    "expr.overloaded": {"pt": "Sobrecarregado (100%)", "en": "Overloaded (100%)"},
    "expr.error": {"pt": "Erro", "en": "Error"},
    "expr.rate_limited": {"pt": "Rate Limited (429)", "en": "Rate Limited (429)"},
    "expr.sleeping": {"pt": "Dormindo", "en": "Sleeping"},
    "expr.yawning": {"pt": "Bocejando (acordando)", "en": "Yawning (waking up)"},
    "expr.celebration": {"pt": "Comemoração (Reset Semanal)", "en": "Celebration (Weekly Reset)"},
    "expr.happy": {"pt": "Feliz", "en": "Happy"},
    "expr.love": {"pt": "Carinho (1a msg do dia)", "en": "Love (1st message of the day)"},
    "expr.cool": {"pt": "Estiloso (sorte)", "en": "Cool (lucky trigger)"},
}


class _I18nRegistry(QObject):
    """Singleton holding the current language + the language_changed signal."""

    language_changed = pyqtSignal(str)

    def __init__(self):
        super().__init__()
        self.current_language = DEFAULT_LANGUAGE

    def set_language(self, code):
        code = code if code in ("pt", "en") else DEFAULT_LANGUAGE
        if code == self.current_language:
            return
        self.current_language = code
        self.language_changed.emit(code)


registry = _I18nRegistry()


def set_language(code):
    """Updates the current language and fires i18n.registry.language_changed
    for every widget that connected to it. Does nothing (no signal fired) if
    `code` is already the current language."""
    registry.set_language(code)


def get_language():
    return registry.current_language


def tr(key, **kwargs):
    """Looks up STRINGS[key][current_language], falling back to "pt" if the
    key exists but has no entry for the current language, and to the raw key
    wrapped as "[missing:key]" if the key doesn't exist at all. Never raises
    on a lookup — this is UI text, a missing translation should be visibly
    obvious but not fatal. Supports str.format(**kwargs) interpolation."""
    entry = STRINGS.get(key)
    if entry is None:
        return f"[missing:{key}]"
    text = entry.get(registry.current_language)
    if text is None:
        text = entry.get(DEFAULT_LANGUAGE, f"[missing:{key}]")
    if kwargs:
        try:
            return text.format(**kwargs)
        except (KeyError, IndexError):
            return text
    return text


def tr_expr_label(expr):
    """Translates an expression dict's label via expr.<key>, falling back to
    the raw expressions.py label if no expr.<key> translation exists (so
    nothing ever goes blank for a key we didn't anticipate)."""
    key = f"expr.{expr['key']}"
    if key not in STRINGS:
        return expr["label"]
    return tr(key)
