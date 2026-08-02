# ClawdIO Daemon

O daemon é a peça de software que conecta o Claude Code (rodando no seu PC) ao mascote físico ESP32. Ele roda localmente, lê a atividade e o consumo de tokens da sua sessão do Claude, e expõe tudo isso em um pequeno servidor HTTP que o ESP32 consulta continuamente para decidir qual animação/expressão mostrar no display.

Em resumo, o daemon faz três coisas:

* **Coleta** — observa o arquivo JSONL local de atividade do Claude Code (`jsonl_watcher.py`) e, opcionalmente, consulta a API da Anthropic (`collector.py`) para obter o uso real de tokens da sessão/semana.
* **Serve** — expõe esse estado via HTTP (`server.py`) em `/api/status`, no formato JSON leve que o firmware do ESP32 espera.
* **Anuncia-se** — responde a um broadcast UDP de descoberta (`discovery.py`) para que o ESP32 encontre o IP do daemon na rede local automaticamente, sem configuração manual.

---

## Como rodar

Existem duas formas de usar o daemon no dia a dia. Para uso normal, a recomendada é a primeira.

### 1. ClawdIO Desktop (recomendado para a maioria dos usuários)

Um aplicativo de bandeja (system tray) com interface gráfica escura, chamado **ClawdIO**, que substitui o terminal para o uso do dia a dia.

1. Baixe o instalador mais recente na página de [Releases do GitHub](../../releases) do projeto.
2. Rode o instalador (`ClawdIOSetup.exe` ou similar). A instalação é por usuário, não exige permissão de administrador, e é feita em `%LOCALAPPDATA%\Programs\ClawdIO`.
3. Durante a instalação, deixe marcada a opção "Iniciar com o Windows" (vem marcada por padrão) para que o ClawdIO suba sozinho, minimizado, sempre que você ligar o PC.
4. Pronto — o ClawdIO fica na bandeja do sistema, rodando em Modo Automático (uso real: JSONL local + polling da API Anthropic) assim que abre. Clique no ícone da bandeja para abrir a janela e trocar de modo (Galeria, Personalizado) a qualquer momento. Fechar a janela minimiza para a bandeja em vez de encerrar o processo.

### 2. CLI de terminal (Rich)

A interface original, em modo texto, continua disponível para quem prefere terminal ou está numa máquina de desenvolvimento onde não quer instalar nada:

```
run_cli.bat
```

ou, manualmente:

```
pip install -r requirements.txt
python cli.py
```

O CLI tem os mesmos três modos do ClawdIO Desktop (Automático, Galeria, Personalizado), navegáveis por um menu no terminal.

---

## Setup de desenvolvimento

Dentro da pasta `daemon/`:

```
pip install -r requirements.txt
```

Depois, rode qualquer uma das duas interfaces diretamente:

```
python cli.py             # CLI de terminal (Rich)
python gui/app_gui.py     # GUI ClawdIO (PyQt6)
```

### Buildando o instalador você mesmo

O instalador Windows é gerado a partir da raiz do repositório:

```
pwsh installer/build.ps1
```

Isso empacota a GUI com PyInstaller e gera o instalador com Inno Setup. É necessário ter o [Inno Setup](https://jrsoftware.org/isdl.php) instalado separadamente na máquina de build. O executável final do instalador é gravado em `installer/dist/`.

---

## Configuração

O daemon lê as seguintes variáveis de ambiente (também pode usar um arquivo `.env` na pasta `daemon/`):

| Variável | Padrão | Descrição |
| :--- | :--- | :--- |
| `CLAWDIO_PORT` | `52943` | Porta do servidor HTTP local (`/api/status`) que o ESP32 consulta. |
| `CLAWDIO_POLL_INTERVAL` | `300` (segundos) | Intervalo entre consultas à API da Anthropic para atualizar o uso real de tokens. |

---

## Como funciona

* **Servidor HTTP** — `/api/status`, na porta `52943` por padrão, é consultado repetidamente pelo ESP32 e retorna um JSON leve com o uso de sessão/semana (`s`, `w`), tempo até o reset (`sr`, `wr`) e a atividade atual (`act`), entre outros campos.
* **Descoberta UDP** — na porta `52944`, o daemon escuta por um broadcast (`CLAWDIO_DISCOVER`) enviado pelo ESP32 e responde com `CLAWDIO_HERE:<porta>`, permitindo que o dispositivo encontre o IP do daemon na rede local automaticamente, sem precisar configurar IP manualmente.
* **Credenciais do Claude Code** — o token de acesso é lido diretamente dos arquivos de credenciais do Claude Code, na seguinte ordem de tentativa (`credentials.py`):
  * `~/.claude/.credentials.json`
  * `%LOCALAPPDATA%\Claude\.credentials.json` (Windows)
  * `%APPDATA%\Claude\.credentials.json` (Windows)

  Se nenhum token for encontrado, rode `claude login` para autenticar o Claude Code normalmente — o daemon reaproveita essa mesma sessão.

---

## Licença

Este projeto é open-source. Veja o arquivo [`LICENSE`](../LICENSE) na raiz do repositório (MIT).
