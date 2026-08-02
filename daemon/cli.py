"""
ClawdIO — painel de controle interativo do daemon.

Três modos:
  1) Automático     — o daemon.py de sempre (JSONL local + polling real da API Anthropic).
  2) Galeria         — navegue por todas as 22 expressões do mascote e envie qualquer uma pro
                        dispositivo na hora ('e'). Todas são forçáveis, sem exceção — o firmware
                        tem um hook de debug-override que trava o estado escolhido e some com o
                        velocímetro/porcentagem/timer, deixando só o mascote em tela.
  3) Personalizado    — trave uma única expressão, ou monte um loop configurável entre várias.

Uma expressão forçada fica travada até você mandar 'a'/"Destravar" ou voltar
ao Modo Automático — igual um enfeite de mesa que você decide quando trocar.

O servidor HTTP (/api/status) e a descoberta UDP ficam de pé o tempo todo,
independente do modo — só muda quem está alimentando o estado compartilhado.
"""

import os
import sys
import time
import socket

try:
    from rich.console import Console, Group
    from rich.panel import Panel
    from rich.table import Table
    from rich.live import Live
    from rich.align import Align
    from rich.text import Text
    from rich.prompt import Prompt, IntPrompt
    from rich import box
except ImportError:
    print("Falta a dependência 'rich'. Rode: pip install -r requirements.txt")
    sys.exit(1)

from dotenv import load_dotenv

import server
import daemon as daemon_core
from jsonl_watcher import JsonlWatcher
from expressions import EXPRESSIONS

console = Console()
LOCAL_IP = "127.0.0.1"

def _local_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"

def _clear():
    console.clear()

def _header(subtitle, port):
    info = (
        f"[dim]Servidor:[/dim] http://{LOCAL_IP}:{port}/api/status"
        f"   [dim]Descoberta UDP:[/dim] porta 52944"
    )
    console.print(Panel(Align.center(info), title=f"[bold]ClawdIO — {subtitle}[/bold]",
                         border_style="blue", box=box.ROUNDED))
    console.print()

def _send_expression(expr):
    # The firmware's debug-override hook (StateMachine::enter_debug_state)
    # forces the exact state and hides gauge/%/timer on its own — nothing
    # else to merge in here.
    server.update_state(expr["payload"])

def _unlock():
    """Hands control back to the firmware's own state machine."""
    server.update_state({"dbg_state": "auto"})

def _art_panel(expr, index=None, total=None):
    title = expr["label"]
    if index is not None:
        title = f"[{index}/{total}] {title}"
    return Panel(expr["art"], title=title, border_style="magenta", box=box.ROUNDED, width=30)

def run_automatic_mode(port):
    _unlock()  # release any expression forced from the gallery/custom modes
    _clear()
    _header("Modo Automático", port)
    console.print("[green]Rodando com uso real: atividade local (JSONL) + polling da API Anthropic.[/green]")
    console.print("[dim]Ctrl+C para voltar ao menu.[/dim]\n")

    poll_interval = int(os.environ.get("CLAWDIO_POLL_INTERVAL", "300"))
    watcher = JsonlWatcher()
    watcher.start()
    try:
        daemon_core.run_automatic(poll_interval, watcher)
    except KeyboardInterrupt:
        pass
    finally:
        watcher.stop()

def gallery_mode(port):
    idx = 0
    total = len(EXPRESSIONS)
    while True:
        _clear()
        _header("Galeria de Expressões", port)
        expr = EXPRESSIONS[idx]
        console.print(Align.center(_art_panel(expr, idx + 1, total)))
        console.print()
        console.print(Align.center(f"[dim]Normalmente: {expr['flavor']}[/dim]"))
        console.print()
        console.print(Align.center(
            "[bold]n[/bold]=próxima  [bold]p[/bold]=anterior  [bold]e[/bold]=enviar  [bold]a[/bold]=automático  "
            "[bold]q[/bold]=voltar  (ou digite um número da lista)"
        ))
        cmd = Prompt.ask(">", default="n").strip().lower()
        if cmd == "q":
            return
        elif cmd == "n":
            idx = (idx + 1) % total
        elif cmd == "p":
            idx = (idx - 1) % total
        elif cmd == "e":
            _send_expression(expr)
            console.print(f"[green]Enviado ao dispositivo:[/green] {expr['label']}")
            time.sleep(1)
        elif cmd == "a":
            _unlock()
            console.print("[green]Destravado — o dispositivo voltou a reagir sozinho.[/green]")
            time.sleep(1.2)
        elif cmd.isdigit():
            i = int(cmd) - 1
            if 0 <= i < total:
                idx = i

def _pick_expression_table(port, title):
    _clear()
    _header(title, port)
    table = Table(box=box.SIMPLE)
    table.add_column("#", style="bold cyan")
    table.add_column("Expressão")
    for i, e in enumerate(EXPRESSIONS, 1):
        table.add_row(str(i), e["label"])
    console.print(table)
    return EXPRESSIONS

def fix_single_expression(port):
    choices = _pick_expression_table(port, "Fixar uma Expressão")
    choice = Prompt.ask("Escolha o número (ou [bold]q[/bold] para voltar)", default="q")
    if choice.strip().lower() == "q":
        return
    if not choice.isdigit() or not (1 <= int(choice) <= len(choices)):
        console.print("[red]Número inválido.[/red]")
        time.sleep(1.2)
        return
    expr = choices[int(choice) - 1]
    _send_expression(expr)
    _clear()
    _header("Expressão Fixada", port)
    console.print(Align.center(_art_panel(expr)))
    console.print()
    console.print(Align.center(f"[green]OK - \"{expr['label']}\" fixada no dispositivo.[/green]"))
    console.print(Align.center("[dim]Ela fica assim até você escolher outro modo.[/dim]"))
    Prompt.ask("\n[dim]Enter para voltar ao menu[/dim]", default="")

def configurable_loop(port):
    choices = _pick_expression_table(port, "Montar um Loop")
    seq_raw = Prompt.ask("Sequência (números separados por vírgula, ex: 2,5,1)")
    try:
        picks = [int(x.strip()) - 1 for x in seq_raw.split(",") if x.strip()]
        sequence = [choices[i] for i in picks if 0 <= i < len(choices)]
    except ValueError:
        sequence = []
    if not sequence:
        console.print("[red]Nenhuma expressão válida selecionada.[/red]")
        time.sleep(1.5)
        return

    interval = IntPrompt.ask("Intervalo entre trocas (segundos)", default=5)
    if interval < 3:
        console.print("[yellow]Aviso:[/yellow] o dispositivo consulta o servidor a cada 2-5s "
                       "(mais devagar dormindo) — intervalos menores podem pular expressões.")
        time.sleep(2)

    console.print("\n[dim]Loop rodando — Ctrl+C para voltar ao menu.[/dim]")
    time.sleep(1)
    step = 0
    try:
        with Live(console=console, refresh_per_second=4, screen=False) as live:
            while True:
                expr = sequence[step % len(sequence)]
                _send_expression(expr)
                start = time.time()
                while True:
                    elapsed = time.time() - start
                    remaining = max(0.0, interval - elapsed)
                    status = Text(f"{expr['label']}  - próxima em {remaining:0.1f}s", style="bold")
                    body = Group(expr["art"], Text(""), status)
                    live.update(Panel(body, title=f"Loop ({step % len(sequence) + 1}/{len(sequence)})",
                                       border_style="magenta", box=box.ROUNDED, width=34))
                    if remaining <= 0:
                        break
                    time.sleep(0.2)
                step += 1
    except KeyboardInterrupt:
        return

def custom_menu(port):
    while True:
        _clear()
        _header("Modo Personalizado", port)
        table = Table(show_header=False, box=box.SIMPLE)
        table.add_row("[bold cyan]1[/bold cyan]", "Fixar uma única expressão")
        table.add_row("[bold cyan]2[/bold cyan]", "Montar um loop configurável")
        table.add_row("[bold cyan]3[/bold cyan]", "Destravar (voltar ao automático)")
        table.add_row("[bold cyan]0[/bold cyan]", "Voltar")
        console.print(table)
        choice = Prompt.ask("Escolha", choices=["0", "1", "2", "3"], default="0", show_choices=False)
        if choice == "1":
            fix_single_expression(port)
        elif choice == "2":
            configurable_loop(port)
        elif choice == "3":
            _unlock()
            console.print("[green]Destravado — o dispositivo voltou a reagir sozinho.[/green]")
            time.sleep(1.2)
        else:
            return

def main_menu(port):
    while True:
        _clear()
        _header("Menu Principal", port)
        table = Table(show_header=False, box=box.SIMPLE, padding=(0, 2))
        table.add_row("[bold cyan]1[/bold cyan]", "Modo Automático", "uso real (JSONL + API Anthropic)")
        table.add_row("[bold cyan]2[/bold cyan]", "Galeria de Expressões", "navegue e teste cada uma no dispositivo")
        table.add_row("[bold cyan]3[/bold cyan]", "Modo Personalizado", "trave 1 expressão ou monte um loop")
        table.add_row("[bold cyan]0[/bold cyan]", "Sair", "")
        console.print(table)
        choice = Prompt.ask("Escolha", choices=["0", "1", "2", "3"], default="0", show_choices=False)
        if choice == "1":
            run_automatic_mode(port)
        elif choice == "2":
            gallery_mode(port)
        elif choice == "3":
            custom_menu(port)
        else:
            return

def main():
    load_dotenv()
    port = int(os.environ.get("CLAWDIO_PORT", "52943"))

    global LOCAL_IP
    LOCAL_IP = _local_ip()

    daemon_core.bootstrap(port)

    console.print(f"[bold green]ClawdIO iniciado[/bold green] — http://{LOCAL_IP}:{port}")
    time.sleep(0.6)

    main_menu(port)
    console.print("\n[bold]Até mais![/bold]")

if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        console.print("\n[bold]Encerrando...[/bold]")
