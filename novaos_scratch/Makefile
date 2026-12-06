.PHONY: all kernel repo isos clean

all: isos

kernel:
	bash tools/build_kernel.sh /tmp/n275_chk

repo:
	python3 tools/build_nosp27500_repo.py /tmp/nosp_repo_27500

isos:
	bash tools/build_27500_isos.sh

clean:
	rm -rf /tmp/n275_chk /tmp/nosp_repo_27500 /tmp/nosp_elf_27500 /tmp/novaos_br_objs
