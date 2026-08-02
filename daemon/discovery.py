import socket
import threading
import logging

def start_discovery_server(http_port=52943, discovery_port=52944):
    def serve():
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        # Allows broadcasting and reusing address
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind(('', discovery_port))
        
        logging.info(f"UDP Discovery listening on port {discovery_port}")
        
        while True:
            try:
                data, addr = sock.recvfrom(1024)
                msg = data.decode('utf-8', errors='ignore')
                
                if 'CLAWDIO_DISCOVER' in msg:
                    logging.info(f"Discovery request from {addr[0]}:{addr[1]}")
                    response = f"CLAWDIO_HERE:{http_port}".encode('utf-8')
                    # Send response back to the sender
                    sock.sendto(response, addr)
            except Exception as e:
                logging.error(f"Discovery error: {e}")
                
    t = threading.Thread(target=serve, daemon=True)
    t.start()
