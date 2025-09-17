#!/bin/bash
# STT Service Control Script
# Manages the systemd STT service

set -e

SERVICE_NAME="stt-service"
SERVICE_URL="http://localhost:8080"

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
NC='\033[0m' # No Color

print_status() {
    echo -e "${BLUE}=== STT Service Status ===${NC}"
    sudo systemctl status $SERVICE_NAME --no-pager -l
    echo ""
}

print_logs() {
    echo -e "${BLUE}=== Recent Service Logs ===${NC}"
    sudo journalctl -u $SERVICE_NAME --no-pager -l -n 20
    echo ""
}

test_service() {
    echo -e "${BLUE}=== Testing Service ===${NC}"

    # Test health endpoint
    echo -n "Health check: "
    if curl -s "$SERVICE_URL/health" | grep -q "OK"; then
        echo -e "${GREEN}PASS${NC}"
    else
        echo -e "${RED}FAIL${NC}"
        return 1
    fi

    # Test status endpoint
    echo -n "Status endpoint: "
    if curl -s "$SERVICE_URL/status" | grep -q "queue_running"; then
        echo -e "${GREEN}PASS${NC}"
    else
        echo -e "${RED}FAIL${NC}"
        return 1
    fi

    echo -e "${GREEN}Service is working correctly!${NC}"
}

case "$1" in
    start)
        echo -e "${BLUE}Starting STT service...${NC}"
        sudo systemctl start $SERVICE_NAME
        sleep 2
        print_status
        test_service
        ;;
    stop)
        echo -e "${BLUE}Stopping STT service...${NC}"
        sudo systemctl stop $SERVICE_NAME
        print_status
        ;;
    restart)
        echo -e "${BLUE}Restarting STT service...${NC}"
        sudo systemctl restart $SERVICE_NAME
        sleep 2
        print_status
        test_service
        ;;
    status)
        print_status
        test_service
        ;;
    logs)
        print_logs
        ;;
    enable)
        echo -e "${BLUE}Enabling STT service for auto-start...${NC}"
        sudo systemctl enable $SERVICE_NAME
        echo -e "${GREEN}Service will now start automatically on boot${NC}"
        ;;
    disable)
        echo -e "${YELLOW}Disabling STT service auto-start...${NC}"
        sudo systemctl disable $SERVICE_NAME
        echo -e "${YELLOW}Service will not start automatically on boot${NC}"
        ;;
    test)
        test_service
        ;;
    youtube)
        if [ -z "$2" ]; then
            echo -e "${RED}Usage: $0 youtube <youtube_url>${NC}"
            exit 1
        fi
        echo -e "${BLUE}Testing YouTube transcription...${NC}"
        curl -X POST -H "Content-Type: application/json" \
             -d "{\"url\":\"$2\"}" \
             "$SERVICE_URL/youtube" | jq .
        ;;
    *)
        echo -e "${BLUE}STT Service Control${NC}"
        echo "Usage: $0 {start|stop|restart|status|logs|enable|disable|test|youtube <url>}"
        echo ""
        echo "Commands:"
        echo "  start     - Start the service"
        echo "  stop      - Stop the service"
        echo "  restart   - Restart the service"
        echo "  status    - Show service status and test endpoints"
        echo "  logs      - Show recent service logs"
        echo "  enable    - Enable auto-start on boot"
        echo "  disable   - Disable auto-start on boot"
        echo "  test      - Test service endpoints"
        echo "  youtube   - Test YouTube transcription with URL"
        echo ""
        echo "Examples:"
        echo "  $0 status"
        echo "  $0 restart"
        echo "  $0 youtube https://www.youtube.com/watch?v=dQw4w9WgXcQ"
        exit 1
        ;;
esac