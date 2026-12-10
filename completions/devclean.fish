complete -c devclean -n '__fish_use_subcommand' -a 'scan clean stats analyze duplicates profile plugin ci watch history restore'
complete -c devclean -n '__fish_seen_subcommand_from plugin' -a 'list info validate enable disable'
complete -c devclean -n '__fish_seen_subcommand_from ci' -a 'scan analyze report clean'
complete -c devclean -l help
complete -c devclean -s V -l version
complete -c devclean -l json
complete -c devclean -l active-only
complete -c devclean -l min-size
complete -c devclean -l max-size
complete -c devclean -l dry-run
complete -c devclean -l sort
complete -c devclean -l reverse
