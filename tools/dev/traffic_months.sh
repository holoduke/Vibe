#!/usr/bin/env bash
# MONTHS OF TRAFFIC (tools/server/traffic_sim.cpp): several worlds side by side, each its own seed, and what they say together.
#   bash tools/dev/traffic_months.sh [worlds=13] [days each=1] [near|far] [build folder=build]
# A day with somebody looking at every place takes about half a minute of one core. The logs: build/lite/months/<seed>.log
n=${1:-13}; days=${2:-1}; how=${3:-near}; exe=${4:-build}/vibe_server${EXE:-}.exe
cd "$(dirname "$0")/../.." && [ -x "$exe" ] || { echo "no $exe: build vibe_server first"; exit 2; }
out=${OUT:-build/lite/months}; mkdir -p $out; rm -f $out/*.log
seq 1 "$n" | xargs -P 13 -I{} sh -c "nice -n 10 $exe --traffic $days {} $how > $out/{}.log 2>&1"
echo "== $n worlds, $days days each, $how"
grep -h "^\[tally\]" $out/*.log | sed 's/^\[tally\] //; s/;/ ;/' | awk -F' ; ' '{split($2,f," "); p=$1; n[p]++; a[p]+=f[2]; if(f[4]>m[p])m[p]=f[4]; l[p]+=f[6]; s[p]+=f[8]; fl[p]+=f[10]; fs[p]+=f[12]; if(f[14]>w[p])w[p]=f[14]}
  END{printf "%-16s %8s %6s %10s %10s %11s %11s %8s\n","place","arrived","most","car>2min","car>10min","foot>2min","foot>10min","worst s"; for(p in n)printf "%-16s %8d %6d %10d %10d %11d %11d %8d\n",p,a[p],m[p],l[p],s[p],fl[p],fs[p],w[p]}' | (read -r h; echo "$h"; sort)
grep -h "^\[total\]" $out/*.log | awk '{for(i=1;i<NF;++i){if($i=="days")d+=$(i+1);if($i=="trips")t+=$(i+1);if($i=="touches")c+=$(i+1);if($i=="held-40s")s+=$(i+1);if($i=="wall"&&$(i+1)>w)w=$(i+1)}} END{printf "%.0f worlds, %.0f days, %d trips (%.0f a day), %d touches seen, %d times one stood over 40 s (queues and lights too), %.0f s\n",NR,d,t,t/d,c,s,w}'
echo "struck $(cat $out/*.log | grep -c 'was struck'), wrecks $(cat $out/*.log | grep -c 'wreck on the road'), left as a wreck by the jam rule $(cat $out/*.log | grep -c 'leaves it as a wreck')"
