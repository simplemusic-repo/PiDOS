#!/usr/bin/env bash
# the share and the web page against smbclient and curl; hostnet runs on 10.9.0.50
cd "$1"; rm -rf t busy; mkdir t; cd t; IP=10.9.0.50; bad=0
s() { smbclient //$IP/pidos -U x%pidos -c "$1" 2>&1; }
ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; bad=1; fi; }
head -c 70000000 /dev/urandom > big.img; head -c 0 /dev/null > null.img; head -c 12345 /dev/urandom > 'Über Größe ß.txt'; echo old > busy.img
s 'ls' | grep -E ' D ' | awk '{print $1}' | grep -v '^\.' | tr '\n' ' '; echo
ok "wrong password" '! smbclient //$IP/pidos -U x%falsch -c ls >/dev/null 2>&1'
ok "put" '[[ $(s "cd hdd; put big.img; put null.img; put busy.img; mkdir Spiele; cd Spiele; put \"Über Größe ß.txt\"" | grep -c "putting") = 4 ]]'
s 'cd hdd; get big.img back.img; get null.img n2; cd Spiele; get "Über Größe ß.txt" u2' > o
ok "big file the same" 'cmp big.img back.img'
ok "empty file" '[[ -f n2 && ! -s n2 ]]'
ok "umlauts" 'cmp "Über Größe ß.txt" u2'
ok "overwrite shorter" 's "cd hdd; put null.img big.img; put \"Über Größe ß.txt\" big.img; get big.img b3" >/dev/null; cmp b3 "Über Größe ß.txt"'
s 'cd hdd; mkdir Disk; cd Disk; put null.img alt.txt' >/dev/null; touch ../busy; s 'cd hdd; get busy.img b6; put null.img busy.img' >/dev/null
ok "folder that is a disk: new file yes, old one no" 's "cd hdd\\Disk; put big.img neu.img; get neu.img b5; put big.img alt.txt; rm alt.txt; ls" > o2; cmp b5 big.img; [[ $(grep -cE "SHARING|WRITE_PROTECTED" o2) -ge 2 ]]'
ok "busy file refused" 's "cd hdd; put null.img busy.img; rm busy.img" | grep -q SHARING; s "cd hdd; get busy.img b4" >/dev/null; cmp b4 busy.img'
rm ../busy; s "cd hdd; deltree Disk" >/dev/null
ok "rename" 's "cd hdd; rename big.img Spiele\\klein.img; ls Spiele\\*" | grep -q klein.img'
ok "folder not empty stays" 's "cd hdd; rmdir Spiele" | grep -q NOT_EMPTY'
ok "delete" 's "cd hdd; deltree Spiele; rm null.img" >/dev/null; ! s "cd hdd; ls" | grep -q "Spiele\|null.img"'
ok "root is safe" 's "mkdir Neu; rmdir hdd; put null.img x" >/dev/null; [[ $(s ls | grep -c " D ") = 9 ]]'
printf 'geheim' > wlan.txt; printf 'zeile\n' > log.txt
ok "of sys only the log" 's "cd sys; put log.txt; put wlan.txt; get log.txt l2; ls" > o3; cmp log.txt l2; ! s "cd sys; get wlan.txt w2" >/dev/null || ! [[ -e w2 ]]; ! grep -q " wlan.txt  " o3; grep -q " log.txt  " o3'
ok "web: the log" '[[ $(curl -s --noproxy "*" "http://$IP/api/get?path=sys/log.txt") = zeile ]]; ! curl -s --noproxy "*" "http://$IP/api/get?path=sys/wlan.txt" | grep -q geheim'
ok "web: sys is hidden" '! curl -s --noproxy "*" "http://$IP/api/list?dir=sys" | grep -q files'
c() { curl -s --noproxy '*' -m 60 "$@"; }
ok "web: upload" '[[ $(c -T big.img "http://$IP/api/up?path=cd/a.iso") = ok ]]'
ok "web: download" 'c "http://$IP/api/get?path=cd/a.iso" -o w; cmp w big.img'
ok "web: list" 'c "http://$IP/api/list?dir=cd" | grep -q "\"a.iso\",\"s\":70000000"'
ok "web: folder, delete" '[[ $(c -X POST "http://$IP/api/mkdir?path=hdd/Neu")$(c -X POST "http://$IP/api/del?path=hdd/Neu")$(c -X POST "http://$IP/api/del?path=cd/a.iso") = okokok ]]'
ok "soundfonts: over the share and the page" 's "cd soundfonts; put big.img a.sf2; get a.sf2 f1" >/dev/null; cmp f1 big.img; c "http://$IP/api/list?dir=soundfonts" | grep -q "\"a.sf2\""; [[ $(c -T big.img "http://$IP/api/up?path=soundfonts/b.sf2") = ok ]]'
touch ../busy
ok "web: busy" 'c -X POST "http://$IP/api/del?path=hdd/busy.img" | grep -q benutzt'
rm ../busy
for i in 1 2 3; do s "cd roms; put big.img r$i; get r$i q$i" >/dev/null & done; wait
ok "three at once" 'cmp q1 big.img && cmp q2 big.img && cmp q3 big.img'
exit $bad
