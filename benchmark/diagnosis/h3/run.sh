#!/bin/bash
# H3: separate damping of syntactic tokens before the repair, on the apple corpus (3 seeds).
W=/home/thomas/whai
BASE="--dream-at-end --avoid-single-source --candidates-per-word 30 --no-elbow --cosine --min-score 0.2 --prefilter-candidates --max-signature 20 --min-pair-sources 2 --no-cluster-successors --clean-candidate-index"
WORDS="apple pie juice tree orchard blossom cinnamon frost iphone laptop software keynote chip computer device"
cd /home/thomas/whai-exp/h3
for seed in 1 2 3; do
	corpus=/home/thomas/whai-exp/apple_var/s${seed}_fruit-first
	for v in "V1_A4m2:$BASE --stopword-df 0.2 --strip-content-stopwords" "V2_none:$BASE" "V3_syn0:$BASE --syntactic-weight 0" \
	         "V4_syn03:$BASE --syntactic-weight 0.3" "V5_A4m2_syn0:$BASE --stopword-df 0.2 --strip-content-stopwords --syntactic-weight 0" "O_original:"; do
		name=${v%%:*}; opts=${v#*:}
		d=s${seed}_$name; mkdir -p $d; (cd $d && $W/whai train-corpus $corpus $opts > train.log 2>&1 && $W/diag_wordvec brainfile $WORDS --matrix > matrix.tsv)
	done
done
echo done
