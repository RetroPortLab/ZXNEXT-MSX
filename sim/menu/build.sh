F=../../fw; mkdir -p obj; printf '#define CORE_VERSION "%s"\n' "$(tr -d ' \r\n' < ../../VERSION)" > obj/version.h
C="gcc -O1 -g -ffreestanding -fno-builtin -fno-strict-aliasing -w -I$F -I$F/fatfs -I$F/include -Iobj"
for s in main lib input msxkeys fatfs/ff fatfs/ffunicode; do $C -Dmain=fw_main -c $F/$s.c -o obj/$(basename $s).o || exit 1; done
$C -c glue.c -o obj/glue.o && $C -c osd_host.c -o obj/osd.o && gcc -O1 -g -c host.c -o obj/host.o && gcc -o menu obj/*.o -lpthread
