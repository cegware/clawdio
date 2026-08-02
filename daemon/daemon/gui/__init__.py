"""
ClawdIO — PyQt6 desktop GUI for the ClawdIO daemon.

This package is a thin presentation layer over the flat "daemon core"
modules that live one directory up (server.py, daemon.py, discovery.py,
expressions.py, credentials.py, collector.py, jsonl_watcher.py). All of
the business logic (token thresholds, expression payloads, polling
cadence) stays in those modules — see gui/controller.py, which is the
single place in this package allowed to import them directly.
"""
