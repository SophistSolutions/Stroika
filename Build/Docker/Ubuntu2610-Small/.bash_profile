if [ "$BASH" ]; then
  if [ -f ~/.bashrc ]; then
    . ~/.bashrc
  fi
fi
# only in an interactive shell: a script's login shell (e.g. docker exec ... bash -l -c ...) has no use for it
if [[ $- == *i* ]]; then
    echo "See Getting-Started-With-Stroika.md"
fi
