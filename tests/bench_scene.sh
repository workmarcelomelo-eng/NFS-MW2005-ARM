#!/bin/bash
# On the console, in a test folder of its own: bench_scene.sh <binary> <name> VAR=value... plays the career's opening scene
# once (NFSMW_BENCH, runtime/common/bench_scene.h) and leaves bench_scene.txt, clk.txt (clocks, heat) and the log in saida/<name>.
# The installed game's saves are covered by an empty folder meanwhile. Compare the runs with bench_compare.py.
D=/storage/teste-ritmo; R=/storage/roms/ports/nfsmw/gamedata; B=$1; N=$2; shift 2; O=$D/saida/$N
pidof nfsmw.aarch64 >/dev/null && { echo "jogo aberto: nao mexo"; exit 1; }
SAVE="$R/Documents/NFS Most Wanted/MARCELO/MARCELO"; M0=$(sha1sum < "$SAVE")
rm -rf "$O" /tmp/ar; mkdir -p "$O" /tmp/ar; cd $D; ln -f $D/$B $D/nfsmw.aarch64
cp nfsmw.cfg.base nfsmw.cfg; for v in "$@"; do k=${v%%=*}; grep -q "^$k=" nfsmw.cfg && sed -i "s|^$k=.*|$v|" nfsmw.cfg || echo "$v" >> nfsmw.cfg; done
mount --bind /tmp/ar $R/Documents || exit 1
fim() { trap - EXIT INT TERM
  for p in $(pidof nfsmw.aarch64); do grep -q nfsmw-auto.service /proc/$p/cgroup && kill -TERM $p; done
  k=0; while pidof nfsmw.aarch64 >/dev/null && [ $k -lt 30 ]; do sleep 1; k=$((k+1)); done; sleep 2
  pidof nfsmw.aarch64 >/dev/null && { echo "ATENCAO: nao fechou"; return; }
  umount $R/Documents; mv diag_frame_*.ppm bench_scene.txt $O/ 2>/dev/null; cp log.txt nfsmw.cfg $O/
  [ "$(sha1sum < "$SAVE")" = "$M0" ] && echo "save intacto" || echo "SAVE MUDOU"; }
trap fim EXIT; trap 'exit 1' INT TERM
rm -f diag_frame_*.ppm bench_scene.txt; systemctl reset-failed nfsmw-auto 2>/dev/null
T0=$(cat /sys/class/thermal/thermal_zone0/temp)
systemd-run --quiet --collect --unit=nfsmw-auto -E NFSMW_DETACHED=1 -E HOME=/storage -E PATH="$PATH" -E XDG_RUNTIME_DIR=/var/run/0-runtime-dir -E NFSMW_BENCH=1 -E "NFSMW_KEY_SCRIPT=0;" /bin/bash $D/${LANCADOR:-NFSMW.sh}
i=0; while [ $i -lt ${LIMITE:-130} ]; do sleep 1; i=$((i+1)); echo "$i $(cat /sys/devices/system/cpu/cpufreq/policy0/scaling_cur_freq /sys/class/devfreq/ff320000.gpu/cur_freq /sys/class/thermal/thermal_zone0/temp | tr "\n" " ")" >> $O/clk.txt; [ -s bench_scene.txt ] && break; [ $i -gt 12 ] && ! pidof nfsmw.aarch64 >/dev/null && { echo CAIU; break; }; done
echo "$N: $(grep -a 'BENCH. scene over' log.txt) ($i s; $T0 -> $(cat /sys/class/thermal/thermal_zone0/temp))"
