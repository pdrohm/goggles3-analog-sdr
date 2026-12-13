#!/bin/bash
# summary of the per-chunk LOG lines of f8run: runs of the same level
grep "^LOG" "$1" | awk '{split($3,p,"="); pk=p[2]+0; b=(pk<8)?"lo":((pk<32)?"mid":((pk<128)?"mid2":"HI")); if(b!=last){ if(n) printf "%s(n%d,pk~%d) ", last, n, ss/n; n=0; ss=0; last=b } n++; ss+=pk } END{printf "%s(n%d,pk~%d)\n", last, n, ss/n}'
