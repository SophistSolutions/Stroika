# standard thing todo for bash profiles so they include inits you would use for non-interactive shells
# if [ -f ~/.bashrc ]; then . ~/.bashrc; fi ## ~/ doesn't work in MSYS bash for some reason (// not well recieved)

# # DIDNT HELP
# # Without this we get tzset: can't find matching POSIX timezone for Windows timezone "" starting container
# export TZ=America/New_York

if [ -f /.bashrc ]; then . /.bashrc; fi

# only in an interactive shell: a script's login shell (e.g. docker exec ... bash -l -c ...) has no use for it
if [[ $- == *i* ]]; then
    echo "See Getting-Started-With-Stroika.md"
fi
