ARG BASED_ON_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests

FROM $BASED_ON_IMAGE

# Get latest packages system, so can do installs
RUN apt-get update

# Cuz often connect to it via ssh.
# Installing it generates sshd host keys: delete them IN THE SAME RUN (a later RUN would leave them in this layer), so
# the image - which is published - carries no private host key, and no two containers share one. Each container makes
# its own at first start - see stroika-dev-entrypoint.sh.
RUN apt-get install -y openssh-server && rm -f /etc/ssh/ssh_host_*

# handy dev tools to debug, etc...
# strace: the system call a hung thread is blocked in, and the addresses sendto/recvfrom used (with an IPv6 scope id). It
# traces a process it starts; attaching to a running one needs CAP_SYS_PTRACE, which these containers do not have.
# tcpdump -v: what actually went on the wire (a packet's TTL, SSDP/GENA/HTTP messages).
RUN apt-get install -y clang-format curl vim apt-file nodejs iproute2 gdb lldb strace tcpdump

# So a non-root user can run tcpdump: CAP_NET_RAW is all it needs, and Docker grants a container that by default.
RUN apt-get install -y libcap2-bin && setcap cap_net_raw+ep "$(command -v tcpdump)"

# So an ssh session can write a core file. sshd is started by sudo (stroika-dev-entrypoint.sh), and classic sudo (Ubuntu
# 24.04 and before; later ones have sudo-rs, which keeps the caller's limit) sets its command's core size limit to 0 - hard
# limit too, which a container's root cannot raise again (no CAP_SYS_RESOURCE). sudo.conf's setting keeps the limit while sudo
# runs, sudoers' passes it on; neither alone is enough.
RUN if sudo --version | grep -q '^Sudo version'; then \
        echo 'Set disable_coredump false' >> /etc/sudo.conf && \
        echo 'Defaults rlimit_core=default' > /etc/sudoers.d/core-size-limit && chmod 440 /etc/sudoers.d/core-size-limit; \
    fi

EXPOSE 22

# Fixes the old '@todo have not figured out how to get sshd to start automatically'. The work cannot be
# done in a RUN step: these containers bind-mount the host's /etc/passwd, so the user identity and home
# path only exist at container start - see the comments in the script.
COPY Shared-Files/stroika-dev-entrypoint.sh /usr/local/bin/stroika-dev-entrypoint.sh
RUN chmod +x /usr/local/bin/stroika-dev-entrypoint.sh

CMD ["/usr/local/bin/stroika-dev-entrypoint.sh"]
