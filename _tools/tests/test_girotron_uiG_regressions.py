"""Small source-contract tests for integration points in the MINIX image."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]


class IntegrationContracts(unittest.TestCase):
    def test_network_driver_matches_inet_label(self):
        source = (ROOT / "minix/releasetools/girotron-netinit.sh").read_text()
        # O RS so' aceita labels que existam em /etc/system.conf(.d): o script
        # arranca o driver SEM `-label` (o label por omissao e' o nome do
        # binario, que existe em /etc/system.conf.d/<driver>). Um label
        # inventado como "${drv}_0" era recusado com 215 no HP.
        self.assertNotIn('-label "${drv}_0"', source)
        self.assertIn('-args instance=0', source)
        # 2026-12-21 (S43): o `down inet` passou a existir SO' no ramo SEM-IP,
        # com tecto de 2 s: quando o driver nao corresponde a' placa o inet
        # fica preso no ioctl e o marcador girotron-inet.started impedia um
        # pedido seguinte de o voltar a subir. No caminho normal o inet nunca
        # e' derrubado.
        self.assertNotIn("service down inet\n", source)
        self.assertIn("bounded 2 /bin/service down inet", source)
        sem_ip = source.split('if [ -z "$net_ip" ]; then', 1)[1]
        self.assertIn("bounded 2 /bin/service down inet", sem_ip)
        self.assertIn("rm -f /var/run/girotron-inet.started", sem_ip)
        # 2026-12-20: tecto curto (era 15 s) para o `inet` nao prender o VFS --
        # e' o VFS do MINIX (servidor unico) que serve o teclado e o rato.
        self.assertIn("bounded 8 /bin/service", source)

    def test_manual_inet_staging(self):
        source = (ROOT / "Build-GiroTron-RAMRoot-Image.sh").read_text()
        self.assertIn('for service in ("inet", "lwip"):', source)
        self.assertIn('"$STAGE/etc/rc.net"', source)
        self.assertIn("girotron-devmand-run type=file", source)

    def test_ehci_preserves_enabled_owned_and_reset(self):
        source = (ROOT / "minix/drivers/usb/usbd/hcd/ehci/ehci.c").read_text()
        keep = source.split("#define EHCI_PORT_KEEP", 1)[1].split("\n\n", 1)[0]
        for flag in ("EHCI_PORT_PE", "EHCI_PORT_PO", "EHCI_PORT_PR"):
            self.assertIn(flag, keep)
        self.assertIn("status & ~EHCI_PORT_PR, 0", source)
        self.assertIn("status & ~EHCI_PORT_PE, EHCI_PORT_PR", source)

    def test_copy_guards(self):
        source = (ROOT / "minix/commands/girotron/girotron_desktop.c").read_text()
        self.assertIn("if (wrote != got)", source)
        self.assertIn("if (offset != item->size)", source)
        self.assertIn("eolite_drop();", source)
        self.assertIn("CONSOLE_TOOL_PKGIN", source)
        self.assertIn("pasta de destino dentro da origem", source)

    def test_s57_top_bar_usb_and_net_do_not_blink(self):
        """S57 (2026-12-25): o operador via o "USB" do topo a piscar amarelo e
        cinza depois de `rede`/`inet`.  O `access()` aos marcadores de
        /var/run era feito em todas as iteracoes do ciclo (20 Hz) e um `stat`
        falhado durante o netinit punha o icone em cinza num frame e amarelo
        no seguinte.  Agora le-se no maximo uma vez por segundo, o
        usbd.started e' pegajoso e o inet.started precisa de duas falhas
        seguidas.
        """
        source = (ROOT / "minix/commands/girotron/girotron_desktop.c").read_text()
        self.assertIn("static time_t started_checked;", source)
        self.assertIn("static int inet_started_misses;", source)
        self.assertIn("if (started_checked == 0 || now != started_checked) {",
                      source)
        self.assertIn("if (!usbd_started_seen)", source)
        self.assertIn("else if (inet_started_seen && ++inet_started_misses >= 2)",
                      source)
        # o marcador do usbd nao pode desaparecer do icone depois de visto
        bloco = source.split("static void refresh_started_indicators(void)")[1] \
            .split("\n}\n")[0]
        self.assertIn("inet_started_seen = 0;", bloco)
        self.assertIn('if (!usbd_started_seen)\n            usbd_started_seen =',
                      bloco)
        self.assertNotIn("usbd_started_seen = 0", bloco)


if __name__ == "__main__":
    unittest.main()