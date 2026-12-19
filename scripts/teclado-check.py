#!/usr/bin/env python3
"""Teclado em uso (ESP-16): skip link com ancora real, foco visivel
e movimento reduzido no HTML servido (+ CSS externo). Falha se
regredir; ambiente ausente falha alto, nunca pula em silencio."""

import pathlib
import re
import sys

raiz = pathlib.Path(__file__).resolve().parent.parent
candidatos = sorted(
    (
        a
        for a in raiz.rglob("index.html")
        if "node_modules" not in a.parts and "coverage" not in a.parts
    ),
    key=lambda a: len(a.parts),
)
alvo = candidatos[0] if candidatos else None
if alvo is None:
    print("sem index.html")
    sys.exit(1)
html = alvo.read_text(encoding="utf-8", errors="ignore")
css = alvo.parent / "elevacao-a11y.css"
texto = html
if css.exists():
    texto += css.read_text(encoding="utf-8", errors="ignore")
erros = []
if "skip-link" not in texto:
    erros.append("sem skip link")
m = re.search(r'class="skip-link" href="#([^"]+)"', html)
if m and f'id="{m.group(1)}"' not in html:
    erros.append("skip link sem ancora real")
if ":focus-visible" not in texto:
    erros.append("sem foco visivel")
if "prefers-reduced-motion" not in texto:
    erros.append("sem movimento reduzido")
tag_html = re.search(r"<html[^>]*>", html)
if tag_html and "lang=" not in tag_html.group(0):
    erros.append("sem lang")
if re.findall(r'tabindex="[1-9]', html):
    erros.append("tabindex positivo quebra a ordem natural")
if erros:
    print("teclado:", "; ".join(erros))
    sys.exit(1)
print("teclado ok: skip link com ancora, foco visivel, movimento")
