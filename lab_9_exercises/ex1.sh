gcc pager.c -o pager && gcc mmu.c -o mmu || exit 1

P=8
F=4

REFS="R0 R1 R2 R0 R3 R1 R0 R2 R4 R0 R1 R2 W0 R5 R1 R2 R0 R3 R1 R0 R6 R2 R0 R1 R2 R7 R0 R1 W2 R0 \
R3 R1 R2 R0 R4 R0 R1 R2 R5 R0 R1 W1 R2 R6 R0 R1 R2 R0 R7 R1 R2 R0 R3 R0 R1 R2 R4 R0 R1 R2"

for alg in random nfu aging; do
    ./pager $P $F $alg > pager_$alg.txt &
    pid=$!
    sleep 0.5
    ./mmu $P $REFS $pid > mmu_$alg.txt
    wait $pid
    echo "== $alg ==";  grep -E "hit ratio|TLB miss" mmu_$alg.txt
    grep "disk accesses in total" pager_$alg.txt
done
