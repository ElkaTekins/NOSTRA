import http.server
import json
import socketserver
import threading
import time

PORT = 18080

class MockSensorHandler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/health":
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(b'{"ok":true,"device":"NOSTRA-virtual","is_dummy":true}')
        elif self.path == "/status":
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            payload = {
                "phase": "IDLE",
                "is_dummy": True,
                "sensor_profile": "recommended_breath_array_virtual",
                "samples": 60,
                "temp_c": 28.5,
                "rh": 65.2,
                "last_session": {
                    "predicted_class": "Normal_Simulated",
                    "synthetic_scenario": "Normal_Simulated",
                    "vote_share": 0.88,
                    "class_votes": [0.88, 0.08, 0.04],
                    "quality": "simulated",
                    "session_id": "test-session-01",
                    "is_synthetic": True,
                    "interpretation_scope": "synthetic_scenario_only_not_medical_result"
                }
            }
            self.wfile.write(json.dumps(payload).encode("utf-8"))
        else:
            self.send_response(404)
            self.end_headers()

    def do_POST(self):
        if self.path == "/start":
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.end_headers()
            self.wfile.write(b'{"ok":true,"message":"virtual session started","is_dummy":true}')
        else:
            self.send_response(404)
            self.end_headers()

    def log_message(self, format, *args):
        pass

def run():
    with socketserver.TCPServer(("127.0.0.1", PORT), MockSensorHandler) as httpd:
        print(f"Mock sensor running on {PORT}")
        httpd.handle_request()

if __name__ == "__main__":
    run()
