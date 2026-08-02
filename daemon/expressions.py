"""
Mascot expression gallery — mirrors src/state/app_state.h's app_state_t enum.

Every entry can be forced onto the physical device: the firmware now has a
debug-override hook (StateMachine::enter_debug_state(), wired through the
"dbg_state" field in /api/status) that freezes its normal state machine and
displays exactly the state named here, hiding the gauge/percentage/timer so
only the mascot shows — no more "some states can't be previewed" caveat.

Art is built as a plain 7-bit ASCII rich.text.Text (not a markup string) on
purpose: many Windows setups run this from the classic conhost console
(run.bat opens one), which encodes stdout as cp1252 and crashes outright on
box-drawing/emoji glyphs, and a literal backslash in a markup string (the
face's "\\" cheek) gets parsed by Rich as an escape sequence, swallowing the
next tag. Building a Text object sidesteps both problems entirely.
"""

from rich.text import Text

FACE_WIDTH = 15

def _face(left, right, mouth, top="", color="white"):
    """Builds a small boxed ASCII face. left/right/mouth are short glyph tokens."""
    lines = [
        top.center(FACE_WIDTH) if top else "",
        "  .-------.",
        " /         \\",
        f"|  {left:^3}{right:^3} |",
        f"|   {mouth:^5} |",
        " \\_________/",
    ]
    return Text("\n".join(lines), style=color)

# key, label, art, flavor (when this normally happens for real, just context)
_RAW = [
    ("boot", "Inicializando (BOOT)",
     _face("o", "o", "...", top="(BOOT)", color="white"),
     "Ao ligar o dispositivo."),

    ("wifi_setup", "Configurar WiFi",
     _face("?", "?", "...", top="(WIFI)", color="cyan"),
     "Quando não há WiFi salvo."),

    ("connecting_wifi", "Conectando WiFi",
     _face("o", "o", "~", top="(...)", color="cyan"),
     "Enquanto conecta na rede."),

    ("wifi_failed", "WiFi Falhou / Offline",
     _face("x", "x", "!!", top="(X)", color="red"),
     "Quando perde a conexão."),

    ("idle", "Ocioso (IDLE)",
     _face("o", "o", "u"),
     "Estado de repouso padrão."),

    ("thinking", "Pensando",
     _face("o", "o", "o", top="?", color="cyan"),
     "Claude processando."),

    ("reading", "Lendo",
     _face("-", "-", "~", top="[===]", color="cyan"),
     "Claude lendo arquivos."),

    ("working", "Escrevendo / Trabalhando",
     _face("^", "^", "-", top="~~~", color="green"),
     "Claude editando/escrevendo."),

    ("compiling", "Compilando",
     _face("O", "O", "[]", top="{...}", color="yellow"),
     "Claude rodando build/testes."),

    ("answer_finished", "Resposta Pronta",
     _face("^", "^", "u", top="OK", color="green"),
     "Assim que a resposta termina."),

    ("low_tokens", "Tokens Baixos (Aviso)",
     _face("o", "o", "o", top="(!)", color="yellow"),
     "Uso de sessão >= 50%."),

    ("sad", "Triste (Tokens Baixos)",
     _face(";", ";", "n", color="blue"),
     "Uso de sessão >= 80%."),

    ("ending", "Acabando os Tokens",
     _face("x", "x", "n", top="!", color="red"),
     "Uso de sessão >= 95%."),

    ("overloaded", "Sobrecarregado (100%)",
     _face("x", "x", "###", top="!!!", color="red"),
     "Uso de sessão em 100%."),

    ("error", "Erro",
     _face("x", "x", "x", top="/!\\", color="red"),
     "Quando a API retorna erro."),

    ("rate_limited", "Rate Limited (429)",
     _face("o", "o", "-", top="...", color="yellow"),
     "Quando leva um 429 da API."),

    ("sleeping", "Dormindo",
     _face("-", "-", "o", top="zZz", color="blue"),
     "Depois de ~5 min sem atividade."),

    ("yawning", "Bocejando (acordando)",
     _face("-", "-", "O", top="~", color="blue"),
     "Transição ao dormir/acordar."),

    ("celebration", "Comemoração (Reset Semanal)",
     _face("^", "^", "D", top="*'*", color="magenta"),
     "Quando os tokens semanais resetam."),

    ("happy", "Feliz",
     _face("^", "^", "u", color="green"),
     "Depois de Celebration/Resposta."),

    ("love", "Carinho (1a msg do dia)",
     _face("<3", "<3", "u", color="magenta"),
     "Na primeira mensagem do dia."),

    ("cool", "Estiloso (sorte)",
     _face("-", "-", "-", top="B)", color="cyan"),
     "Gatilho raro com tokens sobrando."),
]

EXPRESSIONS = [
    {"key": k, "label": label, "art": art, "flavor": flavor,
     "payload": {"dbg_state": k}}
    for k, label, art, flavor in _RAW
]

def get_expression(key):
    for expr in EXPRESSIONS:
        if expr["key"] == key:
            return expr
    return None
