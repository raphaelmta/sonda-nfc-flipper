#!/usr/bin/env python3
"""Confere pelo ADB o estado real da tela durante um ensaio NFC manual.

Nao muda bloqueio, NFC, carteira ou aplicativos do telefone.
"""

import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import re
import subprocess
import sys
import time


ESTADOS = ("desbloqueado", "bloqueado_tela_acesa", "tela_apagada")


def classificar_estado(nfc, trust):
    tela = re.search(r"(?m)^mScreenState=(\S+)", nfc)
    atual = next((linha for linha in trust.splitlines() if "(current):" in linha), "")
    travado = re.search(r"\bdeviceLocked=([01])\b", atual)
    if not tela or not travado:
        return "inconclusivo"
    par = (tela.group(1), travado.group(1))
    return {
        ("ON_UNLOCKED", "0"): "desbloqueado",
        ("ON_LOCKED", "1"): "bloqueado_tela_acesa",
        ("OFF_LOCKED", "1"): "tela_apagada",
    }.get(par, "inconclusivo")


def estado_estavel(amostras, esperado):
    return bool(amostras) and all(estado == esperado for estado in amostras)


def adb(serial, *args):
    comando = ["adb"]
    if serial:
        comando += ["-s", serial]
    comando += list(args)
    retorno = subprocess.run(comando, text=True, capture_output=True, timeout=12, check=True)
    return retorno.stdout


def amostrar(serial):
    nfc = adb(serial, "shell", "dumpsys", "nfc")
    trust = adb(serial, "shell", "dumpsys", "trust")
    ligado = bool(re.search(r"(?m)^mState=on\s*$", nfc))
    estado = classificar_estado(nfc, trust) if ligado else "inconclusivo"
    return {
        "instante_utc": datetime.now(timezone.utc).isoformat(),
        "estado": estado,
        "nfc_ligado": ligado,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", help="numero ADB se houver mais de um Android")
    sub = parser.add_subparsers(dest="comando", required=True)
    sub.add_parser("status", help="confere uma vez, sem alterar o telefone")
    monitor = sub.add_parser("monitor", help="registra estado durante a medicao manual no Flipper")
    monitor.add_argument("--esperado", choices=ESTADOS, required=True)
    monitor.add_argument("--segundos", type=float, default=20)
    monitor.add_argument("--intervalo", type=float, default=1)
    monitor.add_argument("--saida", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.comando == "status":
            print(json.dumps(amostrar(args.serial), ensure_ascii=False))
            return 0
        if args.segundos <= 0 or args.intervalo <= 0:
            parser.error("segundos e intervalo devem ser positivos")
        metadata = {
            "ev": "sessao_adb",
            "modelo": adb(args.serial, "shell", "getprop", "ro.product.model").strip(),
            "android": adb(args.serial, "shell", "getprop", "ro.build.version.release").strip(),
            "patch": adb(args.serial, "shell", "getprop", "ro.build.version.security_patch").strip(),
            "esperado": args.esperado,
            "limite": "ADB comprova estado amostrado, nao aproximação NFC nem politica da carteira.",
        }
        estados = []
        fim = time.monotonic() + args.segundos
        args.saida.parent.mkdir(parents=True, exist_ok=True)
        with args.saida.open("x", encoding="utf-8") as arquivo:
            arquivo.write(json.dumps(metadata, ensure_ascii=False) + "\n")
            try:
                while True:
                    amostra = amostrar(args.serial)
                    estados.append(amostra["estado"])
                    arquivo.write(json.dumps({"ev": "amostra_adb", **amostra}, ensure_ascii=False) + "\n")
                    arquivo.flush()
                    if time.monotonic() >= fim:
                        break
                    time.sleep(min(args.intervalo, max(0, fim - time.monotonic())))
            except KeyboardInterrupt:
                # O operador encerra na vibracao, antes de mudar o estado da tela.
                pass
            estavel = estado_estavel(estados, args.esperado)
            arquivo.write(json.dumps({"ev": "resultado_adb", "estado_estavel": estavel,
                                      "amostras": len(estados)}, ensure_ascii=False) + "\n")
        print(f"{args.saida}: {len(estados)} amostras; estado estavel={estavel}")
        return 0 if estavel else 2
    except (OSError, subprocess.CalledProcessError, subprocess.TimeoutExpired) as erro:
        print(f"ADB: {erro}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
