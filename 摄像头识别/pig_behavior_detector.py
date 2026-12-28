import cv2
import numpy as np
from ultralytics import YOLO
import paho.mqtt.client as mqtt
import json
import time
from datetime import datetime
from typing import Dict, List, Tuple
import threading


class PigBehaviorDetector:
    def __init__(self, 
                 model_path: str = r'E:\yolo_learning\YOLOv8\yolov8_pig_erbiao\runs\detect\train10\weights\best.pt',
                 camera_id: int = 1,
                 product_id: str = "EIg32r86r2",
                 device_name: str = "pig_camera",
                 token: str = "version=2018-10-31&res=products%2FEIg32r86r2%2Fdevices%2Fpig_camera&et=1797741087&method=md5&sign=UWFUtrRAAz%2FPa%2FX49cnGTg%3D%3D"):
        
        self.model = YOLO(model_path)
        self.camera_id = camera_id
        self.product_id = product_id
        self.device_name = device_name
        self.token = token
        
        self.mqtt_server = "mqtts.heclouds.com"
        self.mqtt_port = 1883
        self.mqtt_client = None
        self.mqtt_connected = False
        
        self.behavior_classes = {
            0: 'Feeding',
            1: 'Drinking',
            2: 'Normal',
            3: 'Aggressive',
            4: 'Biting ears',
            5: 'Biting tail'
        }
        
        self.cap = None
        self.running = False
        self.detection_results = {
            'pig_num': 0,
            'eat_count': 0,
            'drink_count': 0,
            'normal_count': 0,
            'aggressive_count': False,
            'camera_status': True
        }
        
    def on_mqtt_connect(self, client, userdata, flags, rc):
        if rc == 0:
            print("✓ MQTT连接成功")
            self.mqtt_connected = True
            
            reply_topic = f"$sys/{self.product_id}/{self.device_name}/thing/property/post/reply"
            client.subscribe(reply_topic, qos=1)
            print(f"✓ 已订阅响应主题: {reply_topic}")
        else:
            print(f"❌ MQTT连接失败，返回码: {rc}")
            self.mqtt_connected = False
    
    def on_mqtt_message(self, client, userdata, msg):
        try:
            payload = msg.payload.decode('utf-8')
            print(f"\n收到MQTT响应:")
            print(f"  主题: {msg.topic}")
            print(f"  消息: {payload}")
            
            data = json.loads(payload)
            if data.get('code') == 200:
                print("  ✓ 服务器确认上传成功")
            else:
                print(f"  ✗ 服务器返回错误: {data.get('msg', 'Unknown error')}")
        except Exception as e:
            print(f"  解析响应异常: {e}")
    
    def on_mqtt_disconnect(self, client, userdata, rc):
        if rc != 0:
            print(f"⚠ MQTT意外断开，返回码: {rc}")
        self.mqtt_connected = False
    
    def initialize_mqtt(self):
        print("\n正在连接MQTT服务器...")
        print(f"  服务器: {self.mqtt_server}")
        print(f"  端口: {self.mqtt_port}")
        print(f"  客户端ID: {self.device_name}")
        print(f"  用户名: {self.product_id}")
        
        try:
            self.mqtt_client = mqtt.Client(client_id=self.device_name)
            self.mqtt_client.username_pw_set(username=self.product_id, password=self.token)
            
            self.mqtt_client.on_connect = self.on_mqtt_connect
            self.mqtt_client.on_disconnect = self.on_mqtt_disconnect
            self.mqtt_client.on_message = self.on_mqtt_message
            
            self.mqtt_client.connect(self.mqtt_server, self.mqtt_port, 60)
            self.mqtt_client.loop_start()
            
            for i in range(10):
                if self.mqtt_connected:
                    return True
                time.sleep(1)
            
            print("❌ MQTT连接超时")
            return False
            
        except Exception as e:
            print(f"❌ MQTT连接异常: {e}")
            return False
    
    def initialize_camera(self):
        print("正在初始化摄像头...")
        self.cap = cv2.VideoCapture(self.camera_id)
        
        if not self.cap.isOpened():
            print("❌ 无法打开摄像头")
            return False
        
        self.cap.set(cv2.CAP_PROP_FRAME_WIDTH, 1280)
        self.cap.set(cv2.CAP_PROP_FRAME_HEIGHT, 720)
        
        print("✓ 摄像头初始化成功")
        return True
    
    def detect_pigs(self, frame) -> Tuple[np.ndarray, Dict]:
        results = self.model(frame, verbose=False)
        
        detections = {
            'total': 0,
            'feeding': 0,
            'drinking': 0,
            'normal': 0,
            'aggressive': False,
            'boxes': []
        }
        
        for result in results:
            boxes = result.boxes
            if boxes is not None:
                for box in boxes:
                    x1, y1, x2, y2 = box.xyxy[0].cpu().numpy()
                    conf = box.conf[0].cpu().numpy()
                    cls = int(box.cls[0].cpu().numpy())
                    
                    if conf > 0.5:
                        detections['total'] += 1
                        
                        behavior = self.behavior_classes.get(cls, 'Normal')
                        
                        if behavior == 'Feeding':
                            detections['feeding'] += 1
                        elif behavior == 'Drinking':
                            detections['drinking'] += 1
                        elif behavior in ['Aggressive', 'Biting ears', 'Biting tail']:
                            detections['aggressive'] = True
                            detections['total'] += 1
                        else:
                            detections['normal'] += 1
                        
                        detections['boxes'].append({
                            'bbox': [int(x1), int(y1), int(x2), int(y2)],
                            'confidence': float(conf),
                            'class': behavior
                        })
        
        return results[0].plot() if results else frame, detections
    
    def draw_detections(self, frame, detections: Dict) -> np.ndarray:
        display_frame = frame.copy()
        
        for box_info in detections['boxes']:
            x1, y1, x2, y2 = box_info['bbox']
            conf = box_info['confidence']
            behavior = box_info['class']
            
            color = (0, 255, 0)
            if behavior in ['Aggressive', 'Biting ears', 'Biting tail']:
                color = (0, 0, 255)
            elif behavior in ['Feeding', 'Drinking']:
                color = (255, 165, 0)
            
            cv2.rectangle(display_frame, (x1, y1), (x2, y2), color, 2)
            
            label = f"{behavior}: {conf:.2f}"
            cv2.putText(display_frame, label, (x1, y1 - 10),
                       cv2.FONT_HERSHEY_SIMPLEX, 0.5, color, 2)
        
        info_text = [
            f"Total: {detections['total']}",
            f"Feeding: {detections['feeding']}",
            f"Drinking: {detections['drinking']}",
            f"Normal: {detections['normal']}",
            f"Aggressive: {'Yes' if detections['aggressive'] else 'No'}"
        ]
        
        for i, text in enumerate(info_text):
            cv2.putText(display_frame, text, (10, 30 + i * 30),
                       cv2.FONT_HERSHEY_SIMPLEX, 0.7, (255, 255, 255), 2)
        
        return display_frame
    
    def upload_to_onenet(self, detections: Dict) -> bool:
        if not self.mqtt_connected:
            print("❌ MQTT未连接，无法上传数据")
            return False
        
        params = {
            "pig_num": {
                "value": detections['total']
            },
            "eat_count": {
                "value": detections['feeding']
            },
            "drink_count": {
                "value": detections['drinking']
            },
            "normal_count": {
                "value": detections['normal']
            },
            "aggressive_count": {
                "value": detections['aggressive']
            },
            "camera_status": {
                "value": True
            }
        }
        
        topic = f"$sys/{self.product_id}/{self.device_name}/thing/property/post"
        
        payload = json.dumps({
            "id": str(int(time.time())),
            "version": "1.0",
            "params": params
        }, ensure_ascii=False)
        
        try:
            print(f"\n正在上传数据...")
            print(f"  主题: {topic}")
            print(f"  数据: {payload}")
            
            result = self.mqtt_client.publish(topic, payload, qos=1)
            
            if result.rc == mqtt.MQTT_ERR_SUCCESS:
                print(f"  ✓ MQTT发布成功，等待服务器确认...")
                return True
            else:
                print(f"  ❌ MQTT发布失败，错误码: {result.rc}")
                return False
                
        except Exception as e:
            print(f"  ❌ 上传异常: {e}")
            return False
    
    def run_detection(self, upload_interval: int = 10):
        if not self.initialize_mqtt():
            print("❌ MQTT连接失败，无法继续")
            return
        
        if not self.initialize_camera():
            return
        
        print(f"\n开始检测，每{upload_interval}秒上传一次数据")
        print("按 'q' 键退出\n")
        
        self.running = True
        last_upload_time = time.time()
        frame_count = 0
        
        while self.running:
            ret, frame = self.cap.read()
            
            if not ret:
                print("❌ 无法读取摄像头画面")
                break
            
            annotated_frame, detections = self.detect_pigs(frame)
            
            display_frame = self.draw_detections(frame, detections)
            
            cv2.imshow('Pig Behavior Detection', display_frame)
            
            current_time = time.time()
            if current_time - last_upload_time >= upload_interval:
                self.upload_to_onenet(detections)
                last_upload_time = current_time
                print(f"[{datetime.now().strftime('%Y-%m-%d %H:%M:%S')}] 检测到 {detections['total']} 头猪")
            
            if cv2.waitKey(1) & 0xFF == ord('q'):
                print("\n用户退出")
                break
        
        self.cleanup()
    
    def cleanup(self):
        self.running = False
        if self.cap is not None:
            self.cap.release()
        cv2.destroyAllWindows()

        if self.mqtt_client is not None:
            self.mqtt_client.loop_stop()
            self.mqtt_client.disconnect()
            print("[OK] MQTT已断开")

        print("[OK] 资源已释放")


def main():
    import time as time_module

    print("="*70)
    print("  猪只行为实时监测系统")
    print(f"  上传间隔: 10秒")
    print(f"  按 Ctrl+C 停止监控")
    print("="*70)

    detector = PigBehaviorDetector(
        model_path=r'E:\yolo_learning\YOLOv8\yolov8_pig_erbiao\runs\detect\train10\weights\best.pt',
        camera_id=1,
        product_id="EIg32r86r2",
        device_name="pig_camera",
        token="version=2018-10-31&res=products%2FEIg32r86r2%2Fdevices%2Fpig_camera&et=1797741087&method=md5&sign=UWFUtrRAAz%2FPa%2FX49cnGTg%3D%3D"
    )

    print("\n[INFO] 正在启动实时监控...")
    print("-"*70)

    try:
        detector.run_detection(upload_interval=10)
    except KeyboardInterrupt:
        print("\n\n" + "="*70)
        print("  [STOP] 用户中断，停止监控系统")
        print("="*70)
    except Exception as e:
        print(f"\n[ERROR] 监控过程出错: {e}")
        import traceback
        traceback.print_exc()
    finally:
        detector.cleanup()
        print("\n[OK] 系统已安全退出")


if __name__ == "__main__":
    main()
