import importlib.util
from pathlib import Path
import json
import sys
import tempfile
import unittest
from unittest.mock import patch


SPEC = importlib.util.spec_from_file_location(
    "android_bancada", Path(__file__).resolve().parents[1] / "tools" / "android_bancada.py"
)
module = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(module)


class EstadoAndroidTest(unittest.TestCase):
    def test_desbloqueado_e_bloqueado_sao_distintos(self):
        self.assertEqual(
            "desbloqueado",
            module.classificar_estado("mScreenState=ON_UNLOCKED", "(current): deviceLocked=0"),
        )
        self.assertEqual(
            "bloqueado_tela_acesa",
            module.classificar_estado("mScreenState=ON_LOCKED", "(current): deviceLocked=1"),
        )
        self.assertEqual(
            "tela_apagada",
            module.classificar_estado("mScreenState=OFF_LOCKED", "(current): deviceLocked=1"),
        )

    def test_inconsistencia_nao_vira_estado_valido(self):
        self.assertEqual(
            "inconclusivo",
            module.classificar_estado("mScreenState=ON_UNLOCKED", "(current): deviceLocked=1"),
        )
        self.assertEqual("inconclusivo", module.classificar_estado("sem dados", "sem dados"))

    def test_avaliacao_exige_todas_as_amostras_no_estado(self):
        amostras = ["bloqueado_tela_acesa", "bloqueado_tela_acesa"]
        self.assertTrue(module.estado_estavel(amostras, "bloqueado_tela_acesa"))
        self.assertFalse(module.estado_estavel(amostras + ["desbloqueado"], "bloqueado_tela_acesa"))
        self.assertFalse(module.estado_estavel([], "bloqueado_tela_acesa"))

    def test_ctrl_c_fecha_relatorio_com_resultado(self):
        with tempfile.TemporaryDirectory() as pasta:
            saida = Path(pasta) / "estado.jsonl"
            args = ["android_bancada.py", "monitor", "--esperado", "bloqueado_tela_acesa",
                    "--segundos", "30", "--saida", str(saida)]
            with patch.object(sys, "argv", args), patch.object(module, "adb", return_value="teste"), \
                    patch.object(module, "amostrar", return_value={"instante_utc": "agora",
                                                                  "estado": "bloqueado_tela_acesa",
                                                                  "nfc_ligado": True}), \
                    patch.object(module.time, "sleep", side_effect=KeyboardInterrupt):
                self.assertEqual(0, module.main())
            linhas = [json.loads(linha) for linha in saida.read_text().splitlines()]
            self.assertEqual("resultado_adb", linhas[-1]["ev"])
            self.assertTrue(linhas[-1]["estado_estavel"])
            self.assertEqual(1, linhas[-1]["amostras"])


if __name__ == "__main__":
    unittest.main()
