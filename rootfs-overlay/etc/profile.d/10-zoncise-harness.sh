# Make the Zoncise agent harness available to login shells.
case ":$PATH:" in
    *:/opt/zoncise/harness:*) ;;
    *) PATH="/opt/zoncise/harness:$PATH"; export PATH ;;
esac
export ZONCISE_HARNESS=/opt/zoncise/harness/main
