
.PHONY: release debug all

all : debug/Makefile release/Makefile
	make -C debug/ install_vpsim install_qemu
	make -C release/  install_vpsim install_qemu

release: release/vpsim-release/bin/vpsim release/vpsim-release/lib/qemu/vpsim-qemu.so
debug: debug/vpsim-release/bin/vpsim debug/vpsim-release/lib/qemu/vpsim-qemu.so




debug/Makefile : CMakeLists.txt
	mkdir debug -p && cd debug && cmake .. -DCMAKE_BUILD_TYPE=Debug

release/Makefile : CMakeLists.txt
	mkdir release -p && cd release && cmake .. 

%/vpsim-release/bin/vpsim : %/Makefile
	make -C $*/ install_vpsim
	
%/vpsim-release/lib/qemu/vpsim-qemu.so : %/Makefile
	make -C $*/ install_qemu

test : debug/Makefile
	make -C debug/ 
	ctest --test-dir ./debug --tests-regex vpsim[.]unittest
	ctest --test-dir ./debug --tests-regex "vpsim[.](run_simple.*|run_gpp04.*)" -VV 

clean:
	rm -rf build/ debug/ release/ 



test_only :
	cmake -B build_test -S tests
	cmake --build build_test --target compile_elfs 
	ctest --test-dir build_test -R qemu_local

test_qemu:
	cmake -B build_test_qemu -S tests -DTEST_BACKEND=QEMU
	cmake --build build_test_qemu --target compile_elfs
	ctest --test-dir build_test_qemu -R qemu_local --output-on-failure

.PHONY: docker

docker:
	docker build -t vpsim -f docker/Ubuntu.Dockerfile .