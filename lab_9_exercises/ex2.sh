gcc pager.c -o pager && gcc mmu.c -o mmu || exit 1

gen_refs() {
    local P=$1 N=$2 hot=$(( $1 / 5 > 0 ? $1 / 5 : 1 )) refs="" i page
    RANDOM=42
    for ((i = 0; i < N; i++)); do
        if (( RANDOM % 10 < 8 )); then page=$(( RANDOM % hot )); else page=$(( RANDOM % P )); fi
        if (( RANDOM % 4 == 0 )); then refs+="W$page "; else refs+="R$page "; fi
    done
    echo "$refs"
}

for cfg in "10 4" "20 8" "50 10" "50 25" "100 20" "100 50"; do
    set -- $cfg
    P=$1; F=$2
    ./pager $P $F aging > /dev/null &
    pid=$!
    sleep 0.3
    res=$(./mmu $P $(gen_refs $P 300) $pid | grep -E "hit ratio|TLB miss")
    wait $pid
    echo "P=$P F=$F | $(echo $res | tr '\n' ' ')"
done
