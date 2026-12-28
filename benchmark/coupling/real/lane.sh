#!/bin/bash
# usage: lane.sh <corpus> <variant> ...  (runs the given pairs one after the other)
cd /home/thomas/whai-exp/coupling
while [ $# -gt 1 ]; do c=$1; v=$2; shift 2
	PAIR_OUT=$c/pairs_$v.tsv /home/thomas/whai/eval_contrast $c/stats_$v/brainfile $c --max-heads 800 --max-occ 300 --perm 20 > $c/contrast_$v.txt 2> $c/contrast_$v.err
	echo "done $c $v $(date +%H:%M)" >> contrast_chain.log
done
