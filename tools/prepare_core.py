#!/usr/bin/env python3
"""Prepara objeto isolado para auditoria/link futuro; NÃO produz módulo carregável."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
from audit_stock import ELF, EXPECTED_SHA256, audit

PREFIX = "ac6blob_"

def prepare(source, destination, cross):
    # Hash, ELF e relocações precisam ser válidos antes de transformar.
    original_report = audit(source)
    original = source.read_bytes()
    elf = ELF(original)
    public = sorted({s["name"] for s in elf.symbols if s["bind"] in (1,2) and s["name"]})
    if any(not re.fullmatch(r"[A-Za-z_][A-Za-z0-9_.$]*", s) for s in public):
        raise ValueError("símbolo não suportado no mapa de nomes")
    if any(s.startswith(PREFIX) for s in public):
        raise ValueError("entrada já contém o namespace reservado")
    # Diretório novo e exclusivo: nunca reutiliza artefato de outra transformação.
    destination.mkdir(parents=True, exist_ok=False)
    try:
        mapping = destination / "symbols.map"
        mapping.write_text("".join(f"{s} {PREFIX}{s}\n" for s in public))
        output = destination / "wl_core.o"
        command = [cross + "objcopy", "--redefine-syms=" + str(mapping),
            "--remove-section=.modinfo",
            "--remove-section=__param", "--remove-section=.rel__param",
            "--remove-section=.note.gnu.build-id", "--remove-section=.comment",
            "--rename-section", ".gnu.linkonce.this_module=.data.ac6blob_module",
            str(source), str(output)]
        subprocess.run(command, check=True, capture_output=True, text=True)
        prepared = ELF(output.read_bytes())
        leaked = [s["name"] for s in prepared.symbols
                  if s["bind"] in (1,2) and s["name"] and not s["name"].startswith(PREFIX)]
        if leaked:
            raise ValueError("símbolos não isolados: " + ", ".join(leaked))
        sections = {s["name"] for s in prepared.sections}
        if sections & {".modinfo", "__param", ".gnu.linkonce.this_module"}:
            raise ValueError("metadados de módulo antigo sobreviveram")
        # Exigir os dois pontos de entrada do núcleo, sem exportar init_module.
        defined = {s["name"] for s in prepared.symbols if s["section"] != 0}
        if not {PREFIX+"wlc_attach", PREFIX+"wlc_detach"} <= defined:
            raise ValueError("núcleo sem attach/detach esperados")
        # Mapeadores ARM locais ($a/$d) permanecem intocados.
        arm_mappings = lambda e: sorted((s["name"],s["value"]) for s in e.symbols
            if s["name"].startswith(("$a","$d","$t")) and s["bind"] == 0)
        # Seções removidas não devem conter mapeadores de código.
        if arm_mappings(elf) != arm_mappings(prepared):
            raise ValueError("mapeadores ARM alterados")
        result = prepared.report()
        if hashlib.sha256(source.read_bytes()).hexdigest() != EXPECTED_SHA256:
            raise ValueError("o arquivo de origem mudou durante a preparação")
        manifest = dict(schema=1, status="isolated-object-not-loadable-driver",
            source_sha256=original_report["sha256"],
            object_sha256=hashlib.sha256(output.read_bytes()).hexdigest(),
            renamed_symbols=len(public), imports=result["import_count"],
            objcopy=subprocess.check_output([cross+"objcopy","--version"],text=True).splitlines()[0],
            notes=[
                "No ABI adapters or callback replacement implemented yet.",
                "Legacy Linux entrypoints remain present under private names; never call them.",
                "Namespace isolation prevents automatic binding to same-named modern kernel symbols.",
                "Local/direct calls without relocations are not rewritten.",
                "Original init/exit sections are retained; review lifetimes before final module link.",
                "No hardware access or runtime validation performed."
            ])
        (destination/"manifest.json").write_text(json.dumps(manifest,indent=2)+"\n")
        (destination/"abi.json").write_text(json.dumps(result,indent=2)+"\n")
        return manifest
    except Exception:
        # Artefatos de falha ficam explícitos para inspeção; não há SUCCESS.
        (destination/"FAILED").write_text("Preparation failed; do not consume these artifacts.\n")
        raise

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("module",type=Path)
    p.add_argument("--output-dir",required=True,type=Path)
    p.add_argument("--cross-compile",default="arm-linux-gnueabi-")
    a=p.parse_args()
    try:
        result=prepare(a.module,a.output_dir,a.cross_compile)
    except (OSError,ValueError,subprocess.CalledProcessError) as e:
        p.exit(1,f"preparação recusada: {e}\n")
    print(json.dumps(result,indent=2))

if __name__=="__main__":
    main()
