"""
Main window: left nav + 4 pages (Dashboard, Galeria, Personalizado,
Configurações). Only talks to gui.controller.DaemonController - never
imports server/daemon/expressions/etc. directly.

Every static/translatable piece of text is fetched through gui.i18n.tr(...)
and each page connects to i18n.registry.language_changed to re-apply its
text live (see each page's retranslate_ui()) - see gui/i18n.py for the
dict-based i18n layer this all sits on.
"""

import os

from PyQt6.QtCore import Qt
from PyQt6.QtGui import QPixmap
from PyQt6.QtWidgets import (
    QAbstractItemView,
    QCheckBox,
    QComboBox,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QMessageBox,
    QProgressBar,
    QPushButton,
    QScrollArea,
    QSpinBox,
    QSplitter,
    QStackedWidget,
    QVBoxLayout,
    QWidget,
)

from gui import i18n
from gui import settings as gui_settings
from gui import paths as gui_paths
from gui.controller import DaemonController, DISCOVERY_PORT

# ----------------------------------------------------------------------
# imgs/ mapping — see task spec: only these keys have a confident filename
# match. Every other expression key falls back to a plain placeholder tile
# so nothing on screen is ever mislabeled.
# ----------------------------------------------------------------------
IMGS_DIR = gui_paths.imgs_dir()

EXPRESSION_IMAGE_MAP = {
    "idle": "expr_idle.png",
    "boot": "expr_idle.png",
    "thinking": "expr_thinking.png",
    "connecting_wifi": "expr_thinking.png",
    "working": "expr_working.png",
    "sleeping": "expr_sleeping.png",
    "yawning": "expr_yawning.png",
    "celebration": "expr_celebration.png",
    "happy": "expr_happy.png",
    "love": "expr_love.png",
    "cool": "expr_cool.png",
    "low_tokens": "expr_low_tokens.png",
    "overloaded": "expr_overloaded.png",
    "error": "expr_error.png",
    "ending": "expr_ending.png",
    "answer_finished": "expr_happy_eyes.png",
}

# Presentation-only nicety for the dashboard's big mascot: maps the JSONL
# watcher's "act" activity string (local, real-time) onto the closest
# expression key so *something* sensible renders. This is display sugar,
# not a business decision - the firmware's own state machine (and the
# dbg_state override) are still the real source of truth; this mapping is
# only ever a fallback for when there is no dbg_state override active.
ACTIVITY_TO_EXPRESSION_KEY = {
    "idle": "idle",
    "thinking": "thinking",
    "reading": "reading",
    "writing": "working",
    "building": "compiling",
    "done": "answer_finished",
}

# Gauge color thresholds mirror the exact wording in expressions.py's
# flavor text for low_tokens/sad/ending/overloaded (>=50%, >=80%, >=95%,
# 100%) - this is just a color hint on top of numbers the firmware already
# treats as meaningful, not a new decision.
GAUGE_GREEN = "#43c17a"
GAUGE_AMBER = "#e0a83c"
GAUGE_RED = "#e0503c"
# Neither green/amber/red (real thresholds) nor a plain "0%" (which would
# misleadingly read as "you have full quota left") — a distinct grey for
# the genuinely-unknown case: no real API fetch has ever succeeded and
# there's no JSONL calibration to estimate from yet (see usage_estimator.py).
GAUGE_GREY = "#5a5a63"


def gauge_color(value):
    if value >= 80:
        return GAUGE_RED
    if value >= 50:
        return GAUGE_AMBER
    return GAUGE_GREEN


def format_minutes(m):
    try:
        m = int(m)
    except (TypeError, ValueError):
        return i18n.tr("dashboard.gauge.reset_dash")
    if m <= 0:
        return i18n.tr("dashboard.gauge.reset_now")
    h, mm = divmod(m, 60)
    if h > 0:
        return f"{h}h {mm}min"
    return f"{mm}min"


def expr_key_label(key):
    """Translates a raw expression key (e.g. "idle", "thinking" - always one
    of expressions.py's EXPRESSIONS keys when it comes from a real dbg_state)
    into its i18n label, falling back to the raw key itself if there is no
    matching expr.<key> translation (e.g. an unrecognized/future key) so
    nothing ever goes blank."""
    i18n_key = f"expr.{key}"
    if i18n_key not in i18n.STRINGS:
        return key
    return i18n.tr(i18n_key)


# Every imgs/expr_*.png is actually a 4-column x 2-row sprite sheet of
# animation frames on a solid black background (confirmed by inspection:
# e.g. expr_idle.png is 1774x887 = 4x2 cells of ~443x443), not a single
# ready-to-use picture. Showing the whole sheet would render as 8 tiny
# squashed faces in one label. We always crop just the top-left cell
# (frame 0 - a plain "rest" pose in every sheet sampled) for display.
SPRITE_COLS = 4
SPRITE_ROWS = 2
SPRITE_INSET = 3  # trims the sheet's thin white cell-separator lines

_pixmap_cache = {}


def expression_pixmap(key):
    fname = EXPRESSION_IMAGE_MAP.get(key)
    if not fname:
        return None
    if fname in _pixmap_cache:
        return _pixmap_cache[fname]

    path = os.path.join(IMGS_DIR, fname)
    if not os.path.isfile(path):
        return None
    sheet = QPixmap(path)
    if sheet.isNull():
        return None

    cell_w = sheet.width() // SPRITE_COLS
    cell_h = sheet.height() // SPRITE_ROWS
    x = SPRITE_INSET
    y = SPRITE_INSET
    w = max(1, cell_w - 2 * SPRITE_INSET)
    h = max(1, cell_h - 2 * SPRITE_INSET)
    frame = sheet.copy(x, y, w, h)

    _pixmap_cache[fname] = frame
    return frame


class MascotLabel(QLabel):
    """A QLabel that shows either an expression's PNG art or, when no
    confident filename match exists, a plain placeholder tile with the
    expression's label centered - never a guessed/mismatched image."""

    def __init__(self, size=160, parent=None):
        super().__init__(parent)
        self._size = size
        self.setFixedSize(size, size)
        self.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.setWordWrap(True)

    def set_expression(self, key, label):
        pix = expression_pixmap(key)
        if pix is not None:
            self.setObjectName("mascotImage")
            self.setStyleSheet("")
            scaled = pix.scaled(
                self._size, self._size,
                Qt.AspectRatioMode.KeepAspectRatio,
                Qt.TransformationMode.SmoothTransformation,
            )
            self.setPixmap(scaled)
        else:
            self.setPixmap(QPixmap())
            self.setObjectName("mascotPlaceholder")
            self.setText(label)
            self.setStyleSheet(
                "QLabel#mascotPlaceholder {"
                " background-color: #1b1b1f; border: 1px solid #2c2c33;"
                " border-radius: 12px; color: #b8b8c0; font-weight: 600; padding: 8px; }"
            )
        # force stylesheet re-polish
        self.style().unpolish(self)
        self.style().polish(self)


class ExpressionTile(QFrame):
    """One tile in the Galeria grid: art-or-placeholder + label + Enviar."""

    def __init__(self, expr, controller: DaemonController, parent=None):
        super().__init__(parent)
        self.expr = expr
        self.controller = controller
        self.setObjectName("expressionTile")
        self.setFrameShape(QFrame.Shape.StyledPanel)

        layout = QVBoxLayout(self)
        layout.setContentsMargins(10, 10, 10, 10)
        layout.setSpacing(6)

        label = i18n.tr_expr_label(expr)

        self.art = MascotLabel(size=110)
        self.art.set_expression(expr["key"], label)
        layout.addWidget(self.art, alignment=Qt.AlignmentFlag.AlignHCenter)

        self.title = QLabel(label)
        self.title.setWordWrap(True)
        self.title.setAlignment(Qt.AlignmentFlag.AlignHCenter)
        self.title.setObjectName("tileTitle")
        layout.addWidget(self.title)

        self.send_btn = QPushButton(i18n.tr("gallery.send_button"))
        self.send_btn.clicked.connect(self._send)
        layout.addWidget(self.send_btn)

        i18n.registry.language_changed.connect(self.retranslate_ui)

    def retranslate_ui(self):
        label = i18n.tr_expr_label(self.expr)
        self.title.setText(label)
        self.art.set_expression(self.expr["key"], label)
        self.send_btn.setText(i18n.tr("gallery.send_button"))

    def _send(self):
        self.controller.send_expression(self.expr["key"])


# ------------------------------------------------------------------
# Dashboard
# ------------------------------------------------------------------
class DashboardPage(QWidget):
    _MODE_I18N_KEYS = {
        DaemonController.MODE_AUTOMATIC: "dashboard.mode.automatic",
        DaemonController.MODE_GALLERY: "dashboard.mode.gallery",
        DaemonController.MODE_CUSTOM: "dashboard.mode.custom",
    }

    def __init__(self, controller: DaemonController, main_window, parent=None):
        super().__init__(parent)
        self.controller = controller
        self.main_window = main_window

        # Last known live values, kept so retranslate_ui() can re-render
        # everything in the new language without waiting for the next
        # controller update.
        self._last_act = "idle"
        self._last_det = ""
        self._last_mascot_key = "idle"
        # None means "no real percentage known yet" (never fabricate a 0%
        # that would misleadingly read as "full quota available") - only a
        # real int (from a live fetch or a calibrated JSONL estimate) ever
        # goes into these.
        self._last_session_pct = None
        self._last_week_pct = None
        self._last_session_reset = 0
        self._last_week_reset = 0
        self._last_src = None

        root = QVBoxLayout(self)
        root.setContentsMargins(24, 24, 24, 24)
        root.setSpacing(18)

        # Mode banner
        mode_row = QHBoxLayout()
        self.mode_label = QLabel()
        self.mode_label.setObjectName("modeBanner")
        mode_row.addWidget(self.mode_label)
        mode_row.addStretch(1)

        self.btn_auto = QPushButton()
        self.btn_auto.clicked.connect(self.main_window.switch_to_automatic)
        self.btn_gallery = QPushButton()
        self.btn_gallery.clicked.connect(self.main_window.switch_to_gallery_tab)
        self.btn_custom = QPushButton()
        self.btn_custom.clicked.connect(self.main_window.switch_to_custom_tab)
        for b in (self.btn_auto, self.btn_gallery, self.btn_custom):
            b.setObjectName("quickSwitchBtn")
            mode_row.addWidget(b)
        root.addLayout(mode_row)

        # Mascot + activity
        center_row = QHBoxLayout()
        center_row.setSpacing(24)

        self.mascot = MascotLabel(size=180)
        center_row.addWidget(self.mascot, alignment=Qt.AlignmentFlag.AlignTop)

        info_col = QVBoxLayout()
        self.activity_label = QLabel()
        self.activity_label.setObjectName("activityLabel")
        self.detail_label = QLabel("")
        self.detail_label.setObjectName("detailLabel")
        self.detail_label.setWordWrap(True)
        info_col.addWidget(self.activity_label)
        info_col.addWidget(self.detail_label)
        info_col.addSpacing(12)

        info_col.addWidget(self._gauge_block("dashboard.gauge.session", "session"))
        info_col.addWidget(self._gauge_block("dashboard.gauge.week", "week"))
        info_col.addStretch(1)
        center_row.addLayout(info_col, 1)

        root.addLayout(center_row)

        # Connection info
        conn = QFrame()
        conn.setObjectName("connectionCard")
        conn_layout = QVBoxLayout(conn)
        self.conn_http_label = QLabel("")
        self.conn_udp_label = QLabel()
        for lbl in (self.conn_http_label, self.conn_udp_label):
            lbl.setObjectName("connLine")
            conn_layout.addWidget(lbl)
        root.addWidget(conn)

        root.addStretch(1)

        i18n.registry.language_changed.connect(self.retranslate_ui)
        self.retranslate_ui()

        controller.stateChanged.connect(self.on_state_changed)
        controller.modeChanged.connect(self.on_mode_changed)
        self.on_mode_changed(controller.current_mode)

    def _gauge_block(self, title_i18n_key, prefix):
        box = QFrame()
        box.setObjectName("gaugeBlock")
        layout = QVBoxLayout(box)
        layout.setContentsMargins(0, 4, 0, 4)

        title_label = QLabel()
        title_label.setObjectName("gaugeTitle")
        title_label.setProperty("i18nKey", title_i18n_key)
        layout.addWidget(title_label)
        setattr(self, f"{prefix}_title_label", title_label)

        bar = QProgressBar()
        bar.setRange(0, 100)
        bar.setValue(0)
        bar.setTextVisible(True)
        bar.setFixedHeight(16)
        layout.addWidget(bar)
        setattr(self, f"{prefix}_bar", bar)

        reset_label = QLabel()
        reset_label.setObjectName("resetLabel")
        layout.addWidget(reset_label)
        setattr(self, f"{prefix}_reset_label", reset_label)

        return box

    def retranslate_ui(self):
        self.btn_auto.setText(i18n.tr("dashboard.btn_automatic"))
        self.btn_gallery.setText(i18n.tr("dashboard.btn_gallery"))
        self.btn_custom.setText(i18n.tr("dashboard.btn_custom"))
        self.session_title_label.setText(i18n.tr("dashboard.gauge.session"))
        self.week_title_label.setText(i18n.tr("dashboard.gauge.week"))
        self.on_mode_changed(self.controller.current_mode)
        self._refresh_connection_info()
        self._render_activity()
        self._render_mascot()
        self._render_gauges()

    def _refresh_connection_info(self):
        self.conn_http_label.setText(
            i18n.tr("dashboard.conn.http", ip=self.controller.local_ip, port=self.controller.port)
        )
        self.conn_udp_label.setText(i18n.tr("dashboard.conn.udp", port=DISCOVERY_PORT))

    def on_mode_changed(self, mode_key):
        i18n_key = self._MODE_I18N_KEYS.get(mode_key)
        label = i18n.tr(i18n_key) if i18n_key else mode_key
        self.mode_label.setText(i18n.tr("dashboard.mode_banner", mode=label))

    def _render_activity(self):
        self.activity_label.setText(i18n.tr("dashboard.activity_label", act=self._last_act))
        self.detail_label.setText(self._last_det or "")

    def _render_mascot(self):
        label = expr_key_label(self._last_mascot_key)
        self.mascot.set_expression(self._last_mascot_key, label)

    def _render_gauges(self):
        self._apply_gauge(self.session_bar, self.session_reset_label,
                           self._last_session_pct, self._last_session_reset)
        self._apply_gauge(self.week_bar, self.week_reset_label,
                           self._last_week_pct, self._last_week_reset)

    def _apply_gauge(self, bar, reset_label, pct, reset_min):
        """Renders one gauge+reset pair. `pct is None` means "no real number
        known yet" (fresh start with an already-dead token, before any
        successful fetch or JSONL calibration) - shown as an explicit "no
        data" state, never as a fabricated 0%. A real percentage from the
        JSONL fallback estimator (src == "jsonl_estimate") is shown with a
        "~" prefix so it reads as approximate, not authoritative."""
        if pct is None:
            bar.setValue(0)
            bar.setFormat(i18n.tr("dashboard.gauge.no_data"))
            bar.setStyleSheet(f"QProgressBar::chunk {{ background-color: {GAUGE_GREY}; }}")
            reset_label.setText(
                i18n.tr("dashboard.gauge.reset", value=i18n.tr("dashboard.gauge.reset_dash"))
            )
        else:
            is_estimate = self._last_src == "jsonl_estimate"
            bar.setValue(pct)
            bar.setFormat("~%p%" if is_estimate else "%p%")
            bar.setStyleSheet(f"QProgressBar::chunk {{ background-color: {gauge_color(pct)}; }}")
            reset_label.setText(i18n.tr("dashboard.gauge.reset", value=format_minutes(reset_min)))

    def on_state_changed(self, state):
        act = state.get("act", "idle")
        det = state.get("det", "")
        dbg_state = state.get("dbg_state")

        self._last_act = act
        self._last_det = det
        self._render_activity()

        if dbg_state and dbg_state != "auto":
            key = dbg_state
        else:
            key = ACTIVITY_TO_EXPRESSION_KEY.get(act, "idle")
        self._last_mascot_key = key
        self._render_mascot()

        # None (key absent/null) means "no real number known yet" - keep it
        # None rather than coercing to 0, which would render as a real (and
        # misleading) 0% instead of the explicit "no data" state below.
        raw_s = state.get("s")
        raw_w = state.get("w")
        self._last_session_pct = int(raw_s) if raw_s is not None else None
        self._last_week_pct = int(raw_w) if raw_w is not None else None
        self._last_src = state.get("src")
        self._last_session_reset = state.get("sr", 0)
        self._last_week_reset = state.get("wr", 0)
        self._render_gauges()


# ------------------------------------------------------------------
# Galeria
# ------------------------------------------------------------------
class GalleryPage(QWidget):
    def __init__(self, controller: DaemonController, main_window, parent=None):
        super().__init__(parent)
        self.controller = controller
        self.main_window = main_window

        root = QVBoxLayout(self)
        root.setContentsMargins(20, 20, 20, 20)

        header = QHBoxLayout()
        self.title = QLabel()
        self.title.setObjectName("pageTitle")
        header.addWidget(self.title)
        header.addStretch(1)
        self.auto_btn = QPushButton()
        self.auto_btn.clicked.connect(self.main_window.switch_to_automatic)
        header.addWidget(self.auto_btn)
        root.addLayout(header)

        scroll = QScrollArea()
        scroll.setWidgetResizable(True)
        grid_widget = QWidget()
        grid = QGridLayout(grid_widget)
        grid.setSpacing(14)

        columns = 4
        for i, expr in enumerate(controller.expressions()):
            tile = ExpressionTile(expr, controller)
            grid.addWidget(tile, i // columns, i % columns)

        scroll.setWidget(grid_widget)
        root.addWidget(scroll)

        i18n.registry.language_changed.connect(self.retranslate_ui)
        self.retranslate_ui()

    def retranslate_ui(self):
        self.title.setText(i18n.tr("gallery.title"))
        self.auto_btn.setText(i18n.tr("gallery.btn_automatic"))
        self.auto_btn.setToolTip(i18n.tr("gallery.btn_automatic.tooltip"))
        # Each ExpressionTile retranslates itself via its own connection to
        # i18n.registry.language_changed - nothing more to do here.


# ------------------------------------------------------------------
# Personalizado
# ------------------------------------------------------------------
class CustomPage(QWidget):
    def __init__(self, controller: DaemonController, main_window, parent=None):
        super().__init__(parent)
        self.controller = controller
        self.main_window = main_window
        # key -> expr dict, used to retranslate every QListWidgetItem (which
        # only stores the raw key in UserRole) on a language switch.
        self._expr_by_key = {expr["key"]: expr for expr in controller.expressions()}

        root = QVBoxLayout(self)
        root.setContentsMargins(20, 20, 20, 20)
        root.setSpacing(16)

        self.title = QLabel()
        self.title.setObjectName("pageTitle")
        root.addWidget(self.title)

        splitter = QSplitter(Qt.Orientation.Horizontal)

        # --- Fixar uma expressão -------------------------------------
        fix_box = QFrame()
        fix_box.setObjectName("card")
        fix_layout = QVBoxLayout(fix_box)
        self.fix_section_label = self._section_label()
        fix_layout.addWidget(self.fix_section_label)

        self.fix_list = QListWidget()
        for expr in controller.expressions():
            item = QListWidgetItem(i18n.tr_expr_label(expr))
            item.setData(Qt.ItemDataRole.UserRole, expr["key"])
            self.fix_list.addItem(item)
        fix_layout.addWidget(self.fix_list)

        self.fix_btn = QPushButton()
        self.fix_btn.clicked.connect(self._fix_selected)
        fix_layout.addWidget(self.fix_btn)

        splitter.addWidget(fix_box)

        # --- Montar um loop --------------------------------------------
        loop_box = QFrame()
        loop_box.setObjectName("card")
        loop_layout = QVBoxLayout(loop_box)
        self.loop_section_label = self._section_label()
        loop_layout.addWidget(self.loop_section_label)

        pick_row = QHBoxLayout()
        self.loop_source_list = QListWidget()
        for expr in controller.expressions():
            item = QListWidgetItem(i18n.tr_expr_label(expr))
            item.setData(Qt.ItemDataRole.UserRole, expr["key"])
            self.loop_source_list.addItem(item)
        pick_row.addWidget(self.loop_source_list, 1)

        add_col = QVBoxLayout()
        self.add_btn = QPushButton()
        self.add_btn.clicked.connect(self._add_to_sequence)
        self.remove_btn = QPushButton()
        self.remove_btn.clicked.connect(self._remove_from_sequence)
        self.clear_btn = QPushButton()
        self.clear_btn.clicked.connect(self._clear_sequence)
        add_col.addWidget(self.add_btn)
        add_col.addWidget(self.remove_btn)
        add_col.addWidget(self.clear_btn)
        add_col.addStretch(1)
        pick_row.addLayout(add_col)

        self.sequence_list = QListWidget()
        self.sequence_list.setSelectionMode(QAbstractItemView.SelectionMode.SingleSelection)
        pick_row.addWidget(self.sequence_list, 1)

        loop_layout.addLayout(pick_row)

        interval_row = QHBoxLayout()
        self.interval_label = QLabel()
        interval_row.addWidget(self.interval_label)
        self.interval_spin = QSpinBox()
        self.interval_spin.setRange(1, 3600)
        self.interval_spin.setValue(5)
        self.interval_spin.valueChanged.connect(self._on_interval_changed)
        interval_row.addWidget(self.interval_spin)
        interval_row.addStretch(1)
        loop_layout.addLayout(interval_row)

        self.interval_warning = QLabel()
        self.interval_warning.setObjectName("warningLabel")
        self.interval_warning.setWordWrap(True)
        self.interval_warning.setVisible(False)
        loop_layout.addWidget(self.interval_warning)

        loop_btn_row = QHBoxLayout()
        self.start_loop_btn = QPushButton()
        self.start_loop_btn.clicked.connect(self._start_loop)
        self.stop_loop_btn = QPushButton()
        self.stop_loop_btn.clicked.connect(self._stop_loop)
        self.stop_loop_btn.setEnabled(False)
        loop_btn_row.addWidget(self.start_loop_btn)
        loop_btn_row.addWidget(self.stop_loop_btn)
        loop_layout.addLayout(loop_btn_row)

        splitter.addWidget(loop_box)
        splitter.setStretchFactor(0, 1)
        splitter.setStretchFactor(1, 2)

        root.addWidget(splitter, 1)

        unlock_row = QHBoxLayout()
        unlock_row.addStretch(1)
        self.unlock_btn = QPushButton()
        self.unlock_btn.clicked.connect(self._unlock)
        unlock_row.addWidget(self.unlock_btn)
        root.addLayout(unlock_row)

        i18n.registry.language_changed.connect(self.retranslate_ui)
        self.retranslate_ui()

    @staticmethod
    def _section_label():
        lbl = QLabel()
        lbl.setObjectName("sectionLabel")
        return lbl

    def retranslate_ui(self):
        self.title.setText(i18n.tr("custom.title"))
        self.fix_section_label.setText(i18n.tr("custom.fix_section"))
        self.fix_btn.setText(i18n.tr("custom.fix_button"))
        self.loop_section_label.setText(i18n.tr("custom.loop_section"))
        self.add_btn.setText(i18n.tr("custom.add_button"))
        self.remove_btn.setText(i18n.tr("custom.remove_button"))
        self.clear_btn.setText(i18n.tr("custom.clear_button"))
        self.interval_label.setText(i18n.tr("custom.interval_label"))
        self.interval_warning.setText(i18n.tr("custom.interval_warning"))
        self.start_loop_btn.setText(i18n.tr("custom.start_loop_button"))
        self.stop_loop_btn.setText(i18n.tr("custom.stop_loop_button"))
        self.unlock_btn.setText(i18n.tr("custom.unlock_button"))
        self.unlock_btn.setToolTip(i18n.tr("custom.unlock_button.tooltip"))
        self._retranslate_list(self.fix_list)
        self._retranslate_list(self.loop_source_list)
        self._retranslate_list(self.sequence_list)

    def _retranslate_list(self, list_widget):
        for i in range(list_widget.count()):
            item = list_widget.item(i)
            key = item.data(Qt.ItemDataRole.UserRole)
            expr = self._expr_by_key.get(key)
            if expr is not None:
                item.setText(i18n.tr_expr_label(expr))

    def _fix_selected(self):
        item = self.fix_list.currentItem()
        if item is None:
            return
        key = item.data(Qt.ItemDataRole.UserRole)
        self.controller.send_expression(key)

    def _add_to_sequence(self):
        item = self.loop_source_list.currentItem()
        if item is None:
            return
        new_item = QListWidgetItem(item.text())
        new_item.setData(Qt.ItemDataRole.UserRole, item.data(Qt.ItemDataRole.UserRole))
        self.sequence_list.addItem(new_item)

    def _remove_from_sequence(self):
        row = self.sequence_list.currentRow()
        if row >= 0:
            self.sequence_list.takeItem(row)

    def _clear_sequence(self):
        self.sequence_list.clear()

    def _on_interval_changed(self, value):
        self.interval_warning.setVisible(value < 3)

    def _start_loop(self):
        keys = []
        for i in range(self.sequence_list.count()):
            item = self.sequence_list.item(i)
            keys.append(item.data(Qt.ItemDataRole.UserRole))
        if not keys:
            QMessageBox.warning(
                self,
                i18n.tr("custom.empty_loop.title"),
                i18n.tr("custom.empty_loop.text"),
            )
            return
        ok = self.controller.start_custom_loop(keys, self.interval_spin.value())
        if ok:
            self.start_loop_btn.setEnabled(False)
            self.stop_loop_btn.setEnabled(True)

    def _stop_loop(self):
        self.controller.stop_custom_loop()
        self.start_loop_btn.setEnabled(True)
        self.stop_loop_btn.setEnabled(False)

    def _unlock(self):
        self.controller.stop_custom_loop()
        self.start_loop_btn.setEnabled(True)
        self.stop_loop_btn.setEnabled(False)
        self.controller.unlock()


# ------------------------------------------------------------------
# Configurações
# ------------------------------------------------------------------
class SettingsPage(QWidget):
    # (language code, i18n key for its own display name)
    _LANGUAGE_OPTIONS = [("pt", "settings.language.pt"), ("en", "settings.language.en")]

    def __init__(self, controller: DaemonController, main_window, parent=None):
        super().__init__(parent)
        self.controller = controller
        self.main_window = main_window

        root = QVBoxLayout(self)
        root.setContentsMargins(20, 20, 20, 20)
        root.setSpacing(16)

        self.title = QLabel()
        self.title.setObjectName("pageTitle")
        root.addWidget(self.title)

        # --- Language switcher — top of the page, most discoverable spot --
        lang_card = QFrame()
        lang_card.setObjectName("card")
        lang_layout = QHBoxLayout(lang_card)
        self.language_label = QLabel()
        lang_layout.addWidget(self.language_label)
        self.language_combo = QComboBox()
        for code, _i18n_key in self._LANGUAGE_OPTIONS:
            self.language_combo.addItem("", code)  # text filled by retranslate_ui
        current_index = next(
            (i for i, (code, _k) in enumerate(self._LANGUAGE_OPTIONS)
             if code == gui_settings.get_language()),
            0,
        )
        self.language_combo.blockSignals(True)
        self.language_combo.setCurrentIndex(current_index)
        self.language_combo.blockSignals(False)
        self.language_combo.currentIndexChanged.connect(self._on_language_changed)
        lang_layout.addWidget(self.language_combo)
        lang_layout.addStretch(1)
        root.addWidget(lang_card)

        form = QFrame()
        form.setObjectName("card")
        form_layout = QVBoxLayout(form)

        port_row = QHBoxLayout()
        self.port_label = QLabel()
        port_row.addWidget(self.port_label)
        self.port_spin = QSpinBox()
        self.port_spin.setRange(1024, 65535)
        self.port_spin.setValue(gui_settings.get_port())
        self.port_spin.valueChanged.connect(self._on_port_changed)
        port_row.addWidget(self.port_spin)
        port_row.addStretch(1)
        form_layout.addLayout(port_row)

        self.port_notice = QLabel()
        self.port_notice.setObjectName("warningLabel")
        self.port_notice.setVisible(False)
        form_layout.addWidget(self.port_notice)

        poll_row = QHBoxLayout()
        self.poll_label = QLabel()
        poll_row.addWidget(self.poll_label)
        self.poll_spin = QSpinBox()
        self.poll_spin.setRange(30, 3600)
        self.poll_spin.setValue(gui_settings.get_poll_interval())
        self.poll_spin.valueChanged.connect(self._on_poll_changed)
        poll_row.addWidget(self.poll_spin)
        poll_row.addStretch(1)
        form_layout.addLayout(poll_row)

        # setChecked() below reflects the *stored preference* only - it must
        # NOT trigger a real registry write just from building this page, so
        # signals are blocked while we set the initial state. The registry
        # is only ever touched by _on_autostart_toggled(), i.e. a genuine
        # user click.
        self.autostart_check = QCheckBox()
        self.autostart_check.blockSignals(True)
        self.autostart_check.setChecked(gui_settings.get_start_with_windows())
        self.autostart_check.blockSignals(False)
        self.autostart_check.toggled.connect(self._on_autostart_toggled)
        form_layout.addWidget(self.autostart_check)

        self.tray_check = QCheckBox()
        self.tray_check.setChecked(gui_settings.get_minimize_to_tray())
        self.tray_check.toggled.connect(self._on_tray_toggled)
        form_layout.addWidget(self.tray_check)

        root.addWidget(form)

        # --- Token usage thresholds -----------------------------------
        thresholds_card = QFrame()
        thresholds_card.setObjectName("card")
        thresholds_layout = QVBoxLayout(thresholds_card)

        self.token_thresholds_title = QLabel()
        self.token_thresholds_title.setObjectName("sectionLabel")
        thresholds_layout.addWidget(self.token_thresholds_title)

        self.token_thresholds_help = QLabel()
        self.token_thresholds_help.setWordWrap(True)
        thresholds_layout.addWidget(self.token_thresholds_help)

        warning_row = QHBoxLayout()
        self.token_warning_label = QLabel()
        warning_row.addWidget(self.token_warning_label)
        self.token_warning_spin = QSpinBox()
        self.token_warning_spin.setRange(1, 98)
        self.token_warning_spin.setValue(gui_settings.get_token_warning_pct())
        self.token_warning_spin.valueChanged.connect(self._on_token_warning_changed)
        warning_row.addWidget(self.token_warning_spin)
        warning_row.addStretch(1)
        thresholds_layout.addLayout(warning_row)

        low_row = QHBoxLayout()
        self.token_low_label = QLabel()
        low_row.addWidget(self.token_low_label)
        self.token_low_spin = QSpinBox()
        self.token_low_spin.setRange(2, 99)
        self.token_low_spin.setValue(gui_settings.get_token_low_pct())
        self.token_low_spin.valueChanged.connect(self._on_token_low_changed)
        low_row.addWidget(self.token_low_spin)
        low_row.addStretch(1)
        thresholds_layout.addLayout(low_row)

        critical_row = QHBoxLayout()
        self.token_critical_label = QLabel()
        critical_row.addWidget(self.token_critical_label)
        self.token_critical_spin = QSpinBox()
        self.token_critical_spin.setRange(3, 100)
        self.token_critical_spin.setValue(gui_settings.get_token_critical_pct())
        self.token_critical_spin.valueChanged.connect(self._on_token_critical_changed)
        critical_row.addWidget(self.token_critical_spin)
        critical_row.addStretch(1)
        thresholds_layout.addLayout(critical_row)

        root.addWidget(thresholds_card)

        about = QFrame()
        about.setObjectName("card")
        about_layout = QVBoxLayout(about)
        self.about_title = QLabel()
        self.about_title.setObjectName("sectionLabel")
        about_layout.addWidget(self.about_title)
        self.about_text = QLabel()
        self.about_text.setWordWrap(True)
        about_layout.addWidget(self.about_text)
        root.addWidget(about)

        root.addStretch(1)

        i18n.registry.language_changed.connect(self.retranslate_ui)
        self.retranslate_ui()

    def retranslate_ui(self):
        self.title.setText(i18n.tr("settings.title"))
        self.language_label.setText(i18n.tr("settings.language_label"))
        self.language_combo.blockSignals(True)
        for i, (_code, i18n_key) in enumerate(self._LANGUAGE_OPTIONS):
            self.language_combo.setItemText(i, i18n.tr(i18n_key))
        self.language_combo.blockSignals(False)
        self.port_label.setText(i18n.tr("settings.port_label"))
        self.port_notice.setText(i18n.tr("settings.port_notice"))
        self.poll_label.setText(i18n.tr("settings.poll_interval_label"))
        self.token_thresholds_title.setText(i18n.tr("settings.token_thresholds_title"))
        self.token_thresholds_help.setText(i18n.tr("settings.token_thresholds_help"))
        self.token_warning_label.setText(i18n.tr("settings.token_warning_label"))
        self.token_low_label.setText(i18n.tr("settings.token_low_label"))
        self.token_critical_label.setText(i18n.tr("settings.token_critical_label"))
        self.autostart_check.setText(i18n.tr("settings.autostart_label"))
        self.tray_check.setText(i18n.tr("settings.tray_label"))
        self.about_title.setText(i18n.tr("settings.about_title"))
        self.about_text.setText(i18n.tr("settings.about_text"))

    def _on_language_changed(self, index):
        if not (0 <= index < len(self._LANGUAGE_OPTIONS)):
            return
        code, _i18n_key = self._LANGUAGE_OPTIONS[index]
        gui_settings.set_language(code)
        i18n.set_language(code)
        self.controller.set_language(code)

    def _on_port_changed(self, value):
        gui_settings.set_port(value)
        self.port_notice.setVisible(value != self.controller.port)

    def _on_poll_changed(self, value):
        gui_settings.set_poll_interval(value)
        self.controller.set_poll_interval(value)

    # Each threshold must stay strictly below the next one (warning < low <
    # critical) - a spin box that crosses its neighbor nudges it out of the
    # way instead of allowing an order that would never trigger on the device.
    def _on_token_warning_changed(self, value):
        if value >= self.token_low_spin.value():
            self.token_low_spin.blockSignals(True)
            self.token_low_spin.setValue(value + 1)
            self.token_low_spin.blockSignals(False)
            if self.token_low_spin.value() >= self.token_critical_spin.value():
                self.token_critical_spin.blockSignals(True)
                self.token_critical_spin.setValue(self.token_low_spin.value() + 1)
                self.token_critical_spin.blockSignals(False)
        self._save_token_thresholds()

    def _on_token_low_changed(self, value):
        if value <= self.token_warning_spin.value():
            self.token_warning_spin.blockSignals(True)
            self.token_warning_spin.setValue(value - 1)
            self.token_warning_spin.blockSignals(False)
        if value >= self.token_critical_spin.value():
            self.token_critical_spin.blockSignals(True)
            self.token_critical_spin.setValue(value + 1)
            self.token_critical_spin.blockSignals(False)
        self._save_token_thresholds()

    def _on_token_critical_changed(self, value):
        if value <= self.token_low_spin.value():
            self.token_low_spin.blockSignals(True)
            self.token_low_spin.setValue(value - 1)
            self.token_low_spin.blockSignals(False)
            if self.token_low_spin.value() <= self.token_warning_spin.value():
                self.token_warning_spin.blockSignals(True)
                self.token_warning_spin.setValue(self.token_low_spin.value() - 1)
                self.token_warning_spin.blockSignals(False)
        self._save_token_thresholds()

    def _save_token_thresholds(self):
        warning = self.token_warning_spin.value()
        low = self.token_low_spin.value()
        critical = self.token_critical_spin.value()
        gui_settings.set_token_warning_pct(warning)
        gui_settings.set_token_low_pct(low)
        gui_settings.set_token_critical_pct(critical)
        self.controller.set_token_thresholds(warning, low, critical)

    def _on_autostart_toggled(self, checked):
        ok = gui_settings.set_start_with_windows(checked)
        if not ok:
            self.autostart_check.blockSignals(True)
            self.autostart_check.setChecked(not checked)
            self.autostart_check.blockSignals(False)
            QMessageBox.warning(
                self,
                i18n.tr("settings.autostart_failed.title"),
                i18n.tr("settings.autostart_failed.text"),
            )

    def _on_tray_toggled(self, checked):
        gui_settings.set_minimize_to_tray(checked)
        self.main_window.minimize_to_tray = checked


# ------------------------------------------------------------------
# Main window
# ------------------------------------------------------------------
class MainWindow(QMainWindow):
    # Index order drives both the QListWidget rows and the QStackedWidget
    # pages below; kept as i18n keys (not literal text) precisely so that
    # _on_nav_changed()'s index-based mode switching never has to compare
    # against translated, language-dependent strings.
    NAV_I18N_KEYS = ["nav.dashboard", "nav.gallery", "nav.custom", "nav.settings"]
    NAV_INDEX_DASHBOARD = 0
    NAV_INDEX_GALLERY = 1
    NAV_INDEX_CUSTOM = 2
    NAV_INDEX_SETTINGS = 3

    def __init__(self, controller: DaemonController, parent=None):
        super().__init__(parent)
        self.controller = controller
        self.tray = None  # set by app_gui.py after construction
        self.minimize_to_tray = gui_settings.get_minimize_to_tray()
        self._shown_minimize_notice = False

        self.resize(980, 640)

        central = QWidget()
        self.setCentralWidget(central)
        root_layout = QHBoxLayout(central)
        root_layout.setContentsMargins(0, 0, 0, 0)
        root_layout.setSpacing(0)

        self.nav = QListWidget()
        self.nav.setObjectName("navList")
        self.nav.setFixedWidth(180)
        for _key in self.NAV_I18N_KEYS:
            self.nav.addItem(QListWidgetItem())
        root_layout.addWidget(self.nav)

        self.stack = QStackedWidget()
        root_layout.addWidget(self.stack, 1)

        self.dashboard_page = DashboardPage(controller, self)
        self.gallery_page = GalleryPage(controller, self)
        self.custom_page = CustomPage(controller, self)
        self.settings_page = SettingsPage(controller, self)

        for page in (self.dashboard_page, self.gallery_page, self.custom_page, self.settings_page):
            self.stack.addWidget(page)

        self.nav.currentRowChanged.connect(self._on_nav_changed)
        self.nav.setCurrentRow(0)

        i18n.registry.language_changed.connect(self.retranslate_ui)
        self.retranslate_ui()

    # ------------------------------------------------------------------
    def retranslate_ui(self):
        # Brand name "ClawdIO" is a proper noun and stays untranslated in
        # the window title - only descriptive/instructional text elsewhere
        # goes through i18n.tr().
        self.setWindowTitle(i18n.tr("window.title"))
        for i, key in enumerate(self.NAV_I18N_KEYS):
            item = self.nav.item(i)
            if item is not None:
                item.setText(i18n.tr(key))

    # ------------------------------------------------------------------
    def _on_nav_changed(self, index):
        self.stack.setCurrentIndex(index)
        if index == self.NAV_INDEX_GALLERY:
            self.controller.enter_gallery_mode()
        elif index == self.NAV_INDEX_CUSTOM:
            self.controller.enter_custom_mode()
        # Dashboard/Configurações don't force a mode change on their own.

    # ------------------------------------------------------------------
    # Called by tray.py and the Dashboard's quick-switch buttons.
    # ------------------------------------------------------------------
    def switch_to_automatic(self):
        self.controller.start_automatic_mode()
        self.nav.setCurrentRow(self.NAV_INDEX_DASHBOARD)

    def switch_to_gallery_tab(self):
        self.nav.setCurrentRow(self.NAV_INDEX_GALLERY)

    def switch_to_custom_tab(self):
        self.nav.setCurrentRow(self.NAV_INDEX_CUSTOM)

    # ------------------------------------------------------------------
    def closeEvent(self, event):
        if self.minimize_to_tray:
            event.ignore()
            self.hide()
            if self.tray is not None and not self._shown_minimize_notice:
                self.tray.showMessage(
                    i18n.tr("tray.minimized_notice.title"),
                    i18n.tr("tray.minimized_notice.text"),
                )
                self._shown_minimize_notice = True
            return

        # Minimize-to-tray disabled: this really is "quit".
        self.controller.shutdown()
        event.accept()
