#!/usr/bin/env bash
BASE=http://192.168.71.12/
set -eu
: "${BASE:?задай BASE}"
N_USERS=${N_USERS:-3000}; N_VMS=${N_VMS:-6000}; PAR=${PAR:-10}

post() { curl -sS -o /dev/null -w "%{http_code}\n" -X POST "$BASE$1" \
  -H 'Content-Type: application/json' -d "$2"; }
export -f post; export BASE

echo "== тарифы"
printf '%s\n' \
  '{"name":"nano","ram_amount":512,"hd_amount":10,"price":100}' \
  '{"name":"basic","ram_amount":2048,"hd_amount":50,"price":300}' \
  '{"name":"pro","ram_amount":4096,"hd_amount":100,"price":600}' \
  '{"name":"max","ram_amount":16384,"hd_amount":500,"price":2000}' \
  | xargs -d '\n' -n1 bash -c 'post /logic/rate "$1"' _

echo "== пользователи"
seq 1 "$N_USERS" | awk '{r=($1%5==0)?"auth_user":"user";
  printf "{\"email\":\"user%d@example.com\",\"password\":\"pass%d\",\"role\":\"%s\"}\n",$1,$1,r}' \
  | xargs -d '\n' -P"$PAR" -n1 bash -c 'post /logic/user "$1"' _ | sort | uniq -c

curl -sS "$BASE/logic/rate" | jq -r '.[].id' > /tmp/rate_ids
curl -sS "$BASE/logic/user" | jq -r '.[].id' > /tmp/user_ids

echo "== ВМ"
awk -v nv="$N_VMS" '
  FILENAME==ARGV[1]{rates[++r]=$1;next} {users[++u]=$1}
  END{for(n=1;n<=nv;n++) printf "{\"user_id\":%d,\"rate_type\":%d,\"address\":\"10.0.%d.%d\",\"password\":\"vm%d\"}\n",
      users[int((n-1)/2)%u+1], rates[n%r+1], int(n/255), n%255+1, n}' /tmp/rate_ids /tmp/user_ids \
  | xargs -d '\n' -P"$PAR" -n1 bash -c 'post /logic/vm "$1"' _ | sort | uniq -c

echo "users: $(curl -sS "$BASE/logic/user" | jq length)  vms: $(curl -sS "$BASE/logic/vm" | jq length)"