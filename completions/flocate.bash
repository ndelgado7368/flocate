_flocate_complete() {
    local current=${COMP_WORDS[COMP_CWORD]}
    local previous=${COMP_WORDS[COMP_CWORD-1]}
    local options='-d -g -i -ir -u -f -e -n -C -p --init --list --files --status
        --remove --update --check --optimize --prune --group --path --exclude
        --modified --size --open --editor --formats --offset --chunk --json
        --jsonl --csv --help --version'
    COMPREPLY=()
    case "$previous" in
        -d) mapfile -t COMPREPLY < <(command flocate --list 2>/dev/null | grep -F -- "$current") ;;
        --editor) mapfile -t COMPREPLY < <(compgen -c -- "$current") ;;
        *) if [[ $current == -* ]]; then
               mapfile -t COMPREPLY < <(compgen -W "$options" -- "$current")
           fi ;;
    esac
}
complete -o default -F _flocate_complete flocate
