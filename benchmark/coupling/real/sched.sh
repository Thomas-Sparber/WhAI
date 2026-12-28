#!/bin/bash
# memory-aware queue: start the next contrast job only when < 2 eval_contrast run and their RSS sum < 2.6 GB
cd /home/thomas/whai-exp/coupling
stat_ec() { local n=0 r=0; for p in /proc/[0-9]*; do [ "$(readlink $p/exe 2>/dev/null)" = /home/thomas/whai/eval_contrast ] || continue
	n=$((n+1)); r=$((r+$(awk '/VmRSS/{print $2}' $p/status))); done; echo "$n $r"; }
while [ $# -gt 1 ]; do c=$1; v=$2; read n r < <(stat_ec)
	if [ "$n" -lt 2 ] && [ "$r" -lt 2600000 ]; then
		shift 2; echo "start $c $v $(date +%H:%M)"
		( PAIR_OUT=$c/pairs_$v.tsv /usr/bin/time -v /home/thomas/whai/eval_contrast $c/stats_$v/brainfile $c --max-heads 800 --max-occ 300 --perm 20 > $c/contrast_$v.txt 2> $c/contrast_$v.err
		  echo "done $c $v $(date +%H:%M) exit $?" >> contrast_chain.log ) &
		sleep 300
	else sleep 60; fi
done
wait
