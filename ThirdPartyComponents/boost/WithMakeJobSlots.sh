#!/bin/bash
#
# Has boost's b2 share make's job slots, which it takes no part in by itself (it is no jobserver client):
#     WithMakeJobSlots.sh compile <compiler> <argument>...    a compile in one of make's job slots: waits for one, and gives it
#                                                             back after. b2 is given this as its compiler.
#     WithMakeJobSlots.sh run <b2> <argument>...              b2 itself, whose own job slot its compiles have meanwhile
# So b2 may start as many compiles as make runs jobs: only as many run as there are slots, those of make's other jobs counted.
#
# make's free slots are characters in a pipe, which MAKEFLAGS names: a job reads one before it runs, and writes it back after.
# From make 4.4 on it is a named pipe (fifo:<path>); before that, two open files the jobs inherit (<read>,<write>).
#
what=$1; shift
[[ " $MAKEFLAGS " =~ \ --jobserver-auth=([^ ]+)\  ]] || exec "$@"
case "${BASH_REMATCH[1]}" in
    fifo:*) exec {read}<>"${BASH_REMATCH[1]#fifo:}"; write=$read ;;
    *)      read=${BASH_REMATCH[1]%,*}; write=${BASH_REMATCH[1]#*,} ;;
esac
# make 4.3 has the pipe read without waiting: reading it then fails, saying so, while no slot is free
TakeSlot () { until IFS= read -r -N 1 -u "$read" slot 2> /dev/null; do sleep 0.1; done; }
GiveSlot () { printf %s "$slot" >&"$write"; }

if [ "$what" = compile ]; then TakeSlot; else slot=+; GiveSlot; fi
"$@"
status=$?
if [ "$what" = compile ]; then GiveSlot; else TakeSlot; fi
exit $status
