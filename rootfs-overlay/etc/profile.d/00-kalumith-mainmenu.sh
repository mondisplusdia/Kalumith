# Make the installer menu available by name from the root shell.
case ":$PATH:" in
    *:/usr/local/sbin:*) ;;
    *) PATH="/usr/local/sbin:$PATH"; export PATH ;;
esac
export MAINMENU=/usr/local/sbin/mainmenu
