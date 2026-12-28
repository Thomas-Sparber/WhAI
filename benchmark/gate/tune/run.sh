#!/bin/bash
# usage: run.sh <split>   (tune | confirm)
cd /home/thomas/whai-exp/gate; s=$1; E=/home/thomas/whai/eval_gate
/usr/bin/time -v $E /home/thomas/whai-exp/med/O/brainfile enc_$s.tsv --group > enc_$s.out 2> enc_$s.err &
/usr/bin/time -v $E /home/thomas/whai-exp/coupling/cases/brainO/brainfile cases_$s.tsv > cases_$s.out 2> cases_$s.err
wait
/usr/bin/time -v $E /home/thomas/whai-exp/coupling/medquad/brainO/brainfile medquad_$s.tsv > medquad_$s.out 2> medquad_$s.err
echo "done $s $(date +%H:%M)" >> run.log
