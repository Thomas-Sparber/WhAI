#!/bin/bash
# dose-response: coupling p, seed s
p=$1; s=$2; d=p${p}_s$s
python3 /home/thomas/whai/tools_gen_contrast_corpus.py $d --coupling $p --seed $s --cases 3000 > /dev/null
mkdir -p $d/brain && cd $d/brain && /home/thomas/whai/whai train-corpus ../train --stats-only > /dev/null 2>&1 && cd .. && /home/thomas/whai/eval_contrast brain/brainfile . > result.txt 2>&1 && python3 /home/thomas/whai/tools_measure_coupling.py train > coupling.txt 2>&1 && echo "done $d"
