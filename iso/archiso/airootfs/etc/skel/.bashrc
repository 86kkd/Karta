#!/usr/bin/env bash
# Interactive bash defaults for the Karta Live Showcase user.

[[ $- != *i* ]] && return

export EDITOR=vim
export PAGER=less

alias ls='ls --color=auto'
alias ll='ls -lah --color=auto'
alias grep='grep --color=auto'
alias tour='/usr/local/bin/karta-live-tour'

PS1='\[\e[1;34m\]karta-live\[\e[0m\]:\[\e[1;35m\]\w\[\e[0m\]\$ '
