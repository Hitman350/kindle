#!/bin/sh
# Downloads dashboard data on the device. A failed download keeps the previous copy.
#   fetch_dash.sh <dash folder> web
#   fetch_dash.sh <dash folder> cricket                   1 of the 100 daily requests
#   fetch_dash.sh <dash folder> card <match id>           10 of the 100 daily requests
#   fetch_dash.sh <dash folder> football <from> <to> <season from> <season to>   dates as YYYY-MM-DD
#   fetch_dash.sh <dash folder> scores <from> <to>        football scores only, for live matches
D="$1"; F="$D/feeds"; mkdir -p "$F" "$D/crests"
. "$D/city.conf"; . "$D/keys.conf"
COMPS=PL,PD,CL,WC,EC   # both leagues, Champions League, World Cup, Euros
T="$F/$2.$$"; OK=0
trap 'rm -f "$T" "$T.h"' EXIT

# get <name> <url> [curl options]
get() {
  N="$1"; U="$2"; shift 2
  if curl -sfL --compressed -m 40 -D "$T.h" -o "$T" "$@" "$U" && [ -s "$T" ]; then
    mv -f "$T" "$F/$N"; OK=1
  else return 1; fi
}

# Cricket: the key goes in through stdin so it never shows in the process list. Counts requests per UTC day.
cricket() {
  printf 'url = "https://api.cricapi.com/v1/%s&apikey=%s"\n' "$2" "$CRICKET_KEY" | curl -s -m 40 -K - -o "$T"
  HITS=$(sed -n 's/.*"hitsToday":\([0-9]*\).*/\1/p' "$T" 2>/dev/null)
  if [ -z "$HITS" ]; then
    read -r DAY OLD < "$F/hits" 2>/dev/null; [ "$DAY" = "$(date -u +%Y%m%d)" ] || OLD=0
    HITS=$((OLD + $3))
  fi
  echo "$(date -u +%Y%m%d) $HITS" > "$F/hits"
  if grep -q '"status":"success"' "$T" 2>/dev/null; then mv -f "$T" "$F/$1"; OK=1; fi
}

# Football: obey the limits the service reports in its response headers.
football() {
  printf 'header = "X-Auth-Token: %s"\n' "$FOOTBALL_KEY" |
    curl -s -m 40 -K - -D "$T.h" -o "$T" "https://api.football-data.org/v4/$2"
  if grep -q '^HTTP/[0-9.]* 200' "$T.h" 2>/dev/null; then mv -f "$T" "$F/$1"; OK=1; fi
  LEFT=$(sed -n 's/^[Xx]-[Rr]equests-[Aa]vailable-[Mm]inute: *\([0-9]*\).*/\1/p' "$T.h" 2>/dev/null)
  WAIT=$(sed -n 's/^[Xx]-[Rr]equest[Cc]ounter-[Rr]eset: *\([0-9]*\).*/\1/p' "$T.h" 2>/dev/null)
  if [ "${LEFT:-1}" -le 1 ]; then sleep "${WAIT:-60}"; fi
}

case "$2" in
web)
  # Tech news with the photos of its first eight stories. Each photo is downloaded once and removed when its story goes.
  if get news.new 'https://feeds.bbci.co.uk/news/technology/rss.xml'; then
    mkdir -p "$F/photos"; KEEP=' '
    for IMG in $(grep -o '<media:thumbnail[^>]*' "$F/news.new" | sed -n 's/.*url="\([^"]*\)".*/\1/p' | head -8); do
      P="${IMG##*/}"; P="${P%%\?*}"; KEEP="$KEEP$P "
      [ -s "$F/photos/$P" ] || get "photos/$P" "$(echo "$IMG" | sed "s#/standard/240/#/standard/800/#")"
    done
    mv -f "$F/news.new" "$F/news"
    for P in "$F"/photos/*; do case "$KEEP" in *" ${P##*/} "*) ;; *) rm -f "$P" ;; esac; done
    rm -f "$F"/news[1-4].jpg
  fi
  get air "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=$LAT&longitude=$LON&current=us_aqi"
  get weather "https://api.open-meteo.com/v1/forecast?latitude=$LAT&longitude=$LON&current=temperature_2m,weather_code&hourly=precipitation_probability&daily=temperature_2m_max,temperature_2m_min,sunrise,sunset&timezone=Asia%2FKolkata&forecast_days=2" &&
    mv -f "$T.h" "$F/headers"      # tells the dashboard that weather arrived, and the right time
  ;;
cricket) cricket cricket 'cricScore?' 1 ;;
card) cricket card "match_scorecard?id=$3" 10 ;;
scores) football matches "matches?competitions=$COMPS&dateFrom=$3&dateTo=$4" ;;
football)
  football matches "matches?competitions=$COMPS&dateFrom=$3&dateTo=$4"
  for L in PL PD; do
    football "table$L" "competitions/$L/standings"
    football "season$L" "competitions/$L/matches?dateFrom=$5&dateTo=$6"
  done
  # Crests are downloaded once each, a few at a time.
  N=0
  for ID in $(grep -oh 'crests.football-data.org/[0-9]*\.png' "$F/tablePL" "$F/tablePD" "$F/matches" | grep -o '[0-9]*\.png' | sort -u); do
    [ -s "$D/crests/$ID" ] && continue
    curl -sf -m 20 -o "$T" "https://crests.football-data.org/$ID" && mv -f "$T" "$D/crests/$ID"
    N=$((N + 1)); [ "$N" -ge 40 ] && break
    sleep 1
  done
  ;;
esac
[ "$OK" = 1 ] && echo "$(date +%s) $2" > "$F/stamp"
