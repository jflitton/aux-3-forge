# less's checks in A/UX, run by tools/build-port.py --test with pkg, the package and ptyrun
# in /usr/local/bin. ptyrun types at less on a pseudo-terminal; each check looks for output
# only that key's working gives. The sessions run side by side, and each quits less itself.
B=/usr/local/bin
fail=0
check() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
same() { if [ "$1" = "$2" ]; then check 0 "$3"; else check 1 "$3: got '$1'"; fi; }
# saw SESSION TEXT WHAT: that session's screen output has TEXT
saw() { grep "$2" $T/$1.tty >/dev/null; check $? "$3"; }
# session NAME KEYS... -- PROGRAM...: ptyrun, less the NULs that pad for a slow terminal
session() { s=$1; shift; ptyrun "$@" 2>&1 | sed 's/\^@//g' >$T/$s.tty; }

pkg install -y $B/less-*.pkg; check $? "pkg install"
pkg files less
T=/tmp/lesstest
mkdir $T $T/home $T/empty && cd $T || exit 1
HOME=$T/home TERM=mac2cs SHELL=/bin/sh
export HOME TERM SHELL
awk 'END { for (i = 1; i <= 1000; i++)
	print "line-" i (i == 500 || i == 800 ? " needle" : "") }' /dev/null >nums
echo 'the second file' >other
echo 'found by its pattern' >globbed-name
echo 'first line' >grow
echo 'mac\0216text' >mac

less -V | grep '^less 394' >/dev/null; check $? "runs: less -V"
less nums | cmp - nums; check $? "copies its input when it isn't writing to a terminal"
less nosuch >out 2>&1 </dev/null; grep 'nosuch: No such file' out >/dev/null
check $? "says a file is missing"

# a file whose name runs a command in an unpatched less 394 (CVE-2024-32487)
N='e
>HIT'
cd empty
echo 'the odd name opened' >"$N"
cd ..

echo '#command
Z quit' >keys
lesskey -o $HOME/.less keys; check $? "lesskey"
echo '/needle' >want

session page ' ' 'b' 'G' '/\eOA' '^U^U' 'g' '/needle\r' 'n' '=' '\r' 'Z' -- $B/less nums &
session cmds '!expr 6 \\* 7\r' '\r' '|$wc -l\r' '\r' ':e glo*name\r' 'v' ':q!\r' 'q' \
	-- $B/less nums &
session pipe 'G' 'q' -- /bin/sh -c \
	"stty -a >before; cat nums | $B/less; stty -a >after" &
session follow 'F' 'g' 'g' 'g' 'g' 'g' '^C' 'q' -- /bin/sh -c \
	"stty intr '^C'; (sleep 3; echo appended-later >>grow) & $B/less grow" &
session mac 'y' 'q' -- $B/less -N mac &
wait
LESSOPEN='|sed s/second/third/ %s'
export LESSOPEN
session open 'q' -- $B/less other &
LESSOPEN='cp %s copy; echo copy' LESSCLOSE='echo %s %s >closed'
export LESSCLOSE
session close 'q' -- $B/less other &
unset LESSCLOSE
LESSOPEN='|cat %s'
(cd empty; session odd '!echo %\r' '\r' 'q' -- $B/less "$N") &
unset LESSOPEN
(cd empty; session odd2 'q' -- $B/less "$N") &
(TERM=nosuch; session term '\r' 'q' -- $B/less other) &
wait
session hist '/\eOA\r' 'q' -- $B/less nums

saw page 'line-23^M$' "shows the first screen"
saw page 'line-46^M$' "space shows the next"
saw page '\\eM.*line-1' "b goes back, scrolling the screen down (termcap's sr)"
saw page 'line-1000' "G goes to the end"
saw page '\\e\[7mneedle\\e\[m' "/ finds and highlights a pattern"
saw page 'line-800' "n finds the next"
saw page 'lines 800-822/1000' "= says where it is"
saw page 'status 0' "a key that lesskey set up"
saw cmds '\\e>42^M$' "! runs a command (system)"
saw cmds '\\e> *1000^M$' "| gives the file to a command (popen)"
saw cmds 'found by its pattern' ":e finds a file by a pattern (lessecho)"
saw cmds '"globbed-name" 1 line' "v starts vi on the file"
saw pipe 'line-1000' "reads a pipe, and the keys from the terminal"
cmp before after; check $? "leaves the terminal as it was"
saw follow 'appended-later' "F shows what's added to a file"
saw follow 'status 0' "  and control-C stops it"
saw mac '1 mac.*<8E>.*text' "-N numbers lines; a byte over 127 shows as <8E>"
saw open 'the third file' "LESSOPEN filters a file through a pipe"
saw close 'the second file' "LESSOPEN names another file to show"
same "`cat closed`" "other copy" "  and LESSCLOSE is run after"
saw odd 'the odd name opened' "opens a file with a newline in its name"
saw odd2 'the odd name opened' "  without LESSOPEN too"
same "`ls empty | grep -c HIT`" 1 "  and doesn't run what's in the name"
saw term 'terminal is not fully functional' "warns about a terminal it doesn't know"
saw hist '\\e\[7mneedle\\e\[m' "the last search is kept in the history file"
if [ $fail != 0 ]; then
	for s in *.tty; do echo "--- $s:"; cat $s; done
	ls -l . empty
fi
cd /
rm -rf $T

pkg remove -y less; check $? "pkg remove"
if ls $B/less $B/lesskey $B/lessecho >/dev/null 2>&1; then false; fi
check $? "  removed its files"

exit $fail
