#!/usr/bin/env python3
                          
                                                                               
                                                                                 
                                                                       
                                                                   
                                                   
 
                      
                                                                                             
                                                                    

from __future__ import annotations

import shutil
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "scripts/check_network_mode_contract.py"


def run(root: Path) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        ["python3", str(GATE), "--root", str(root)],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )


def main() -> int:
                                                    
    production = run(ROOT)
    assert production.returncode == 0, production.stdout

    with tempfile.TemporaryDirectory(prefix="pcv-network-mode-contract-") as temp:
        fixture = Path(temp)
        ui_target = fixture / "ui/modules/network.js"
        be_target = fixture / "src/modules/network/network_manager.c"
        bootstrap_target = fixture / "src/bootstrap/pcv_bootstrap_single.c"
        ui_target.parent.mkdir(parents=True)
        be_target.parent.mkdir(parents=True)
        bootstrap_target.parent.mkdir(parents=True)
        shutil.copy2(ROOT / "ui/modules/network.js", ui_target)
        shutil.copy2(ROOT / "src/modules/network/network_manager.c", be_target)
        shutil.copy2(ROOT / "src/bootstrap/pcv_bootstrap_single.c", bootstrap_target)
        for name in ("network_firewall.c", "network_firewall_nft.c"):
            shutil.copy2(ROOT / "src/modules/network" / name, be_target.parent / name)
        dhcp_target = be_target.parent / "network_dhcp.c"
        shutil.copy2(ROOT / "src/modules/network/network_dhcp.c", dhcp_target)

        original = ui_target.read_text(encoding="utf-8")
        mutated = original.replace(
            "Object.freeze(['nat', 'isolated', 'routed'])",
            "Object.freeze(['nat', 'isolated', 'routed', 'bridge'])",
            1,
        )
        assert mutated != original, "frontend mutation anchor missing"
        ui_target.write_text(mutated, encoding="utf-8")
        rejected = run(fixture)
        assert rejected.returncode == 1, rejected.stdout
        assert "frontend-only=['bridge']" in rejected.stdout, rejected.stdout

        ui_target.write_text(original, encoding="utf-8")
        backend = be_target.read_text(encoding="utf-8")
        mutated_backend = backend.replace(
            "network_dhcp_start(br, cidr, &dhcp_err)",
            "legacy_dhcp_start(br, cidr, &dhcp_err)",
            1,
        )
        assert mutated_backend != backend, "DHCP convergence mutation anchor missing"
        be_target.write_text(mutated_backend, encoding="utf-8")
        rejected = run(fixture)
        assert rejected.returncode == 1, rejected.stdout
        assert "DHCP 재수렴 계약 누락" in rejected.stdout, rejected.stdout

        be_target.write_text(backend, encoding="utf-8")
        bootstrap = bootstrap_target.read_text(encoding="utf-8")
        mutated_bootstrap = bootstrap.replace(
            "if (network_dhcp_converge_on_boot(def_br, def_cidr, &net_err)) {",
            "if (!dhcp_up && network_dhcp_converge_on_boot(def_br, def_cidr, &net_err)) {",
            1,
        )
        assert mutated_bootstrap != bootstrap, "bootstrap DHCP gate mutation anchor missing"
        bootstrap_target.write_text(mutated_bootstrap, encoding="utf-8")
        rejected = run(fixture)
        assert rejected.returncode == 1, rejected.stdout
        assert "TOCTOU 게이트 잔존" in rejected.stdout, rejected.stdout

        bootstrap_target.write_text(bootstrap, encoding="utf-8")
        dhcp = dhcp_target.read_text(encoding="utf-8")
        mutated_dhcp = dhcp.replace(
            "network_dhcp_start_ex(bridge_name, cidr, TRUE, NULL, &local)",
            "network_dhcp_start_ex(bridge_name, cidr, FALSE, NULL, &local)", 1)
        assert mutated_dhcp != dhcp, "boot convergence DNS mutation anchor missing"
        dhcp_target.write_text(mutated_dhcp, encoding="utf-8")
        rejected = run(fixture)
        assert rejected.returncode == 1, rejected.stdout
        assert "DNS를 켠 DHCP 기동을 하지 않음" in rejected.stdout, rejected.stdout

        dhcp_target.write_text(dhcp, encoding="utf-8")
        mutated_reconcile = bootstrap.replace(
            "if (!network_firewall_reconcile(&gfw_err)) {", "if (FALSE) {", 1)
        assert mutated_reconcile != bootstrap, "bootstrap reconcile mutation anchor missing"
        bootstrap_target.write_text(mutated_reconcile, encoding="utf-8")
        rejected = run(fixture)
        assert rejected.returncode == 1, rejected.stdout
        assert "reconcile 호출 누락" in rejected.stdout, rejected.stdout

        bootstrap_target.write_text(bootstrap, encoding="utf-8")
        gap_anchor = ("    gboolean ok = FALSE;\n"
                      "    if      (g_strcmp0(mode, \"nat\")      == 0) ok = network_firewall_setup_nat     (br, cidr, &error);\n")
        assert backend.count(gap_anchor) == 1, "mode_set teardown gap mutation anchor count"
        mutated_gap = backend.replace(
            gap_anchor,
            "    network_firewall_teardown(br, NULL);\n" + gap_anchor, 1)
        assert mutated_gap != backend, "mode_set teardown gap mutation anchor missing"
        be_target.write_text(mutated_gap, encoding="utf-8")
        rejected = run(fixture)
        assert rejected.returncode == 1, rejected.stdout
        assert "teardown 뒤 setup" in rejected.stdout, rejected.stdout

    print("PASS: network mode contract production scan + FE enum/DHCP/bootstrap + D2 mode_set 틈·reconcile mutations RED")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
