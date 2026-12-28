import requests
import json
import paho.mqtt.client as mqtt
import numpy as np
from sklearn.preprocessing import StandardScaler
from sklearn.neighbors import NearestNeighbors
from datetime import datetime
from typing import Dict, Optional, List


class IntegratedPigMonitoringSystem:
    def __init__(self):
        self.camera_config = {
            "device_name": "pig_camera",
            "product_id": "EIg32r86r2",
            "token": "version=2018-10-31&res=products%2FEIg32r86r2%2Fdevices%2Fpig_camera&et=1797741087&method=md5&sign=UWFUtrRAAz%2FPa%2FX49cnGTg%3D%3D"
        }
        
        self.ear_tag_config = {
            "device_name": "ble_receiver",
            "product_id": "f9Y7QNy2dY",
            "token": "version=2018-10-31&res=products%2Ff9Y7QNy2dY%2Fdevices%2Fble_receiver&et=1797741087&method=md5&sign=nZNkXQxV%2Br%2B%2F9WHu0%2BJ4GA%3D%3D"
        }

        # 健康状态上传目标设备配置
        self.health_status_device_config = {
            "device_name": "pig_000_sta",
            "product_id": "f9Y7QNy2dY",
            "token": "version=2018-10-31&res=products%2Ff9Y7QNy2dY%2Fdevices%2Fpig_000_sta&et=1797731360&method=md5&sign=mVyCD6RfKMiMihMP5OmffA%3D%3D"
        }
        
        self.base_url = "https://iot-api.heclouds.com/thingmodel"
        
        self.mqtt_server = "mqtts.heclouds.com"
        self.mqtt_port = 1883

        self.ear_tag_mqtt_client = None
        self.ear_tag_mqtt_connected = False

        # 健康状态上传设备的MQTT客户端
        self.health_status_mqtt_client = None
        self.health_status_mqtt_connected = False
        
        # KNN模型配置
        self.physiology_weight = 0.6    # 生理特征权重
        self.behavior_weight = 0.3      # 行为特征权重
        self.time_weight = 0.1          # 时间维度权重
        
        self.n_neighbors = 5             # K值
        self.similarity_threshold = 0.8   # 相似度阈值
        self.normal_ratio_threshold = 0.6 # 正常邻居比例阈值
        
        # 特征标准化器
        self.physiology_scaler = StandardScaler()
        
        # 样本库
        self.sample_library = {
            'features': [],      # 融合后的特征向量 (n_samples × 6)
            'labels': [],        # 'normal' 或 'anomaly'
            'raw_data': []       # 原始数据（用于解释）
        }
        
        # 初始化样本库
        self._initialize_sample_library()
    
    def _initialize_sample_library(self):
        """初始化预置的正常和异常样本"""
        
        # 正常样本
        normal_samples = [
            # 白天轻度活动猪
            {'temp': 38.5, 'heart_rate': 80,
             'blood_oxygen': 96, 'acc_avg': 1.35, 'acc_max': 1.85,
             'acc_var': 0.09, 'sports_mark': 1,
             'aggressive': False, 'time_period': 1},

            # 采食中的猪
            {'temp': 38.6, 'heart_rate': 85,
             'blood_oxygen': 95, 'acc_avg': 1.65, 'acc_max': 2.65,
             'acc_var': 0.15, 'sports_mark': 2,
             'aggressive': False, 'time_period': 1},

            # 饮水的猪
            {'temp': 38.4, 'heart_rate': 78,
             'blood_oxygen': 97, 'acc_avg': 1.25, 'acc_max': 1.72,
             'acc_var': 0.07, 'sports_mark': 1,
             'aggressive': False, 'time_period': 1},

            # 休息中的猪
            {'temp': 38.3, 'heart_rate': 72,
             'blood_oxygen': 98, 'acc_avg': 1.02, 'acc_max': 1.15,
             'acc_var': 0.04, 'sports_mark': 0,
             'aggressive': False, 'time_period': 0},

            # 夜间休息
            {'temp': 38.2, 'heart_rate': 70,
             'blood_oxygen': 98, 'acc_avg': 1.00, 'acc_max': 1.08,
             'acc_var': 0.03, 'sports_mark': 0,
             'aggressive': False, 'time_period': 2},

            # 活动量较大的猪
            {'temp': 38.7, 'heart_rate': 90,
             'blood_oxygen': 94, 'acc_avg': 1.95, 'acc_max': 2.15,
             'acc_var': 0.19, 'sports_mark': 2,
             'aggressive': False, 'time_period': 1},

            # 活泼幼崽
            {'temp': 39.2, 'heart_rate': 95,
             'blood_oxygen': 94, 'acc_avg': 2.15, 'acc_max': 2.005,
             'acc_var': 0.26, 'sports_mark': 3,
             'aggressive': False, 'time_period': 1},

            # 正常活动量中等
            {'temp': 38.5, 'heart_rate': 82,
             'blood_oxygen': 95, 'acc_avg': 1.42, 'acc_max': 2.02,
             'acc_var': 0.11, 'sports_mark': 1,
             'aggressive': False, 'time_period': 1},

            # 傍晚安静时段
            {'temp': 38.4, 'heart_rate': 76,
             'blood_oxygen': 97, 'acc_avg': 1.02, 'acc_max': 1.15,
             'acc_var': 0.06, 'sports_mark': 0,
             'aggressive': False, 'time_period': 2}
        ]

        # 异常样本（只使用实际存在的字段 - 符合OneNet数据格式和物理规律）
        anomaly_samples = [
            # 高烧低活动（应该活跃却静止 - 生病征兆）
            {'temp': 40.5, 'heart_rate': 120,
             'blood_oxygen': 88, 'acc_avg': 1.01, 'acc_max': 1.06,
             'acc_var': 0.02, 'sports_mark': 0,
             'aggressive': False, 'time_period': 1},

            # 高心率+攻击行为（剧烈活动且异常攻击）
            {'temp': 39.8, 'heart_rate': 115,
             'blood_oxygen': 91, 'acc_avg': 3.65, 'acc_max': 4.58,
             'acc_var': 0.29, 'sports_mark': 3,
             'aggressive': True, 'time_period': 1},

            # 低血氧+低活动（血氧不足导致无力，但仍有重力）
            {'temp': 38.9, 'heart_rate': 105,
             'blood_oxygen': 89, 'acc_avg': 1.03, 'acc_max': 1.12,
             'acc_var': 0.04, 'sports_mark': 0,
             'aggressive': False, 'time_period': 1},

            # 体温偏低（代谢缓慢，轻度活动都困难）
            {'temp': 37.2, 'heart_rate': 65,
             'blood_oxygen': 93, 'acc_avg': 1.22, 'acc_max': 1.62,
             'acc_var': 0.08, 'sports_mark': 1,
             'aggressive': False, 'time_period': 1}
        ]
        
        # 第一步：收集所有样本的原始生理特征用于拟合StandardScaler
        all_physiology_features = []
        
        for sample in normal_samples + anomaly_samples:
            physiology = self._preprocess_ear_tag_data(sample)
            all_physiology_features.append(physiology)
        
        # 第二步：用所有样本的生理特征拟合StandardScaler
        if len(all_physiology_features) > 0:
            all_physiology = np.array(all_physiology_features)
            self.physiology_scaler.fit(all_physiology)
            print(f"StandardScaler已用{len(all_physiology)}个样本拟合")
        
        # 第三步：处理并添加每个样本到样本库（此时scaler已拟合）
        for sample in normal_samples:
            features = self._preprocess_and_fuse(sample)
            self.sample_library['features'].append(features)
            self.sample_library['labels'].append('normal')
            self.sample_library['raw_data'].append(sample)
        
        for sample in anomaly_samples:
            features = self._preprocess_and_fuse(sample)
            self.sample_library['features'].append(features)
            self.sample_library['labels'].append('anomaly')
            self.sample_library['raw_data'].append(sample)
        
        print(f"[OK] KNN样本库初始化完成")
        print(f"  正常样本: {len(normal_samples)} 个")
        print(f"  异常样本: {len(anomaly_samples)} 个")
    
    def _preprocess_ear_tag_data(self, ear_tag_data: Dict) -> np.ndarray:
        # 提取基础数据
        temp = self._safe_float(ear_tag_data.get('temp', 38.5))
        heart_rate = self._safe_float(ear_tag_data.get('heart_rate', 80))
        blood_oxygen = self._safe_float(ear_tag_data.get('blood_oxygen', 95))

        # 运动相关数据
        acc_avg = self._safe_float(ear_tag_data.get('acc_avg', 1))
        acc_max = self._safe_float(ear_tag_data.get('acc_max', 1.5))
        acc_var = self._safe_float(ear_tag_data.get('acc_var', 0.1))
        sports_mark = self._safe_int(ear_tag_data.get('sports_mark', 1))  # 默认轻度活动

        # 将sports_mark从[0,3]归一化到[0,1]范围
        sports_mark_normalized = sports_mark / 3.0

        # 计算运动量特征（加权组合多个运动指标）
        # 权重设计：加速度数据占75%，运动标记占25%
        movement_feature = (
            acc_avg * 0.30 +                    # 加速度均值 - 整体活动水平
            acc_max * 0.25 +                    # 加速度峰值 - 最大活动强度
            acc_var * 0.20 +                    # 加速度方差 - 活动稳定性
            sports_mark_normalized * 0.25      # 运动标记(归一化) - 活动等级
        )

        # 返回4维生理特征向量（全部基于真实数据！）
        physiology_features = np.array([
            temp,           # 第1维: 体温
            heart_rate,     # 第2维: 心率
            blood_oxygen,   # 第3维: 血氧
            movement_feature # 第4维: 综合运动量
        ])

        return physiology_features
    
    def _preprocess_camera_data(self, camera_data: Dict) -> np.ndarray:
        pig_num = self._safe_int(camera_data.get('pig_num', 8))
        eat_count = self._safe_int(camera_data.get('eat_count', 0))
        drink_count = self._safe_int(camera_data.get('drink_count', 0))
        aggressive_count = camera_data.get('aggressive_count', False)
        
        # 处理布尔值
        if isinstance(aggressive_count, str):
            aggressive_flag = 1 if aggressive_count.lower() == 'true' else 0
        elif isinstance(aggressive_count, bool):
            aggressive_flag = 1 if aggressive_count else 0
        else:
            aggressive_flag = 0
        
        # 行为编码：异常行为=0，正常行为=1
        if aggressive_flag == 1:
            behavior_encoded = 0  # 攻击行为 → 异常
        else:
            behavior_encoded = 1  # 默认正常
        
        return np.array([behavior_encoded])
    
    def _preprocess_time_feature(self) -> np.ndarray:
        hour = datetime.now().hour
        
        if 0 <= hour < 6:
            time_period = 0      # 凌晨
        elif 6 <= hour < 18:
            time_period = 1      # 白天
        else:
            time_period = 2      # 夜间
        
        # 归一化
        time_normalized = time_period / 2.0
        
        return np.array([time_normalized])
    
    def _preprocess_and_fuse(self, data: Dict) -> np.ndarray:
        # 提取各模态特征
        physiology = data.get('physiology', self._preprocess_ear_tag_data(data))
        behavior = data.get('behavior', self._preprocess_camera_data(data))
        time_feat = data.get('time', self._preprocess_time_feature())
        
        # 标准化生理特征（scaler已在初始化时拟合）
        try:
            physiology_scaled = self.physiology_scaler.transform(
                physiology.reshape(1, -1)
            ).flatten()
        except Exception:
            physiology_scaled = physiology
        
        # 时间特征已经归一化
        time_scaled = time_feat
        
        # 加权融合
        weighted_physiology = physiology_scaled * self.physiology_weight
        weighted_behavior = behavior * self.behavior_weight
        weighted_time = time_scaled * self.time_weight
        
        # 拼接成6维特征向量
        fused_features = np.concatenate([
            weighted_physiology,   # 4维 (权重0.6)
            weighted_behavior,     # 1维 (权重0.3)
            weighted_time          # 1维 (权重0.1)
        ])
        
        return fused_features
    
    def _knn_predict(self, query_features: np.ndarray) -> Dict:
        if len(self.sample_library['features']) < self.n_neighbors:
            return {
                'status': 'insufficient_samples',
                'similarity_score': 0.0,
                'normal_ratio': 0.0,
                'message': f'样本不足，需要至少{self.n_neighbors}个样本'
            }
        
        # 将样本库转换为numpy数组
        sample_features = np.array(self.sample_library['features'])
        
        # 使用NearestNeighbors进行KNN搜索
        nbrs = NearestNeighbors(
            n_neighbors=min(self.n_neighbors, len(sample_features)),
            metric='euclidean'
        )
        nbrs.fit(sample_features)
        
        # 查询最近的k个邻居
        distances, indices = nbrs.kneighbors(query_features.reshape(1, -1))
        distances = distances[0]
        indices = indices[0]
        
        # 计算相似度 (转换为0-1范围)
        max_distance = np.sqrt(len(query_features))  # 6维空间最大距离 ≈ 2.45
        similarities = 1 - (distances / max_distance)
        avg_similarity = float(np.mean(similarities))
        
        # 统计邻居标签
        neighbor_labels = [self.sample_library['labels'][idx] for idx in indices]
        normal_count = neighbor_labels.count('normal')
        normal_ratio = normal_count / len(neighbor_labels)

        # 智能分级判定（比简单的阈值判断更合理）
        if avg_similarity >= self.similarity_threshold and normal_ratio >= self.normal_ratio_threshold:
            # 情况1: 相似度高 + 正常邻居多 → 完全正常
            is_normal = True
            health_level = 'normal'
        elif normal_ratio == 1.0 and avg_similarity >= 0.65:
            # 情况2: 所有邻居都是正常的，相似度尚可(≥0.65) → 基本正常
            is_normal = True
            health_level = 'slight_deviation'
        else:
            # 情况3: 相似度低 或 有异常邻居 → 确实异常
            is_normal = False
            if normal_ratio < self.normal_ratio_threshold:
                health_level = 'abnormal_with_anomaly_neighbors'
            else:
                health_level = 'low_similarity'
        
        return {
            'status': 'success',
            'is_normal': is_normal,
            'health_level': health_level,
            'similarity_score': round(avg_similarity, 4),
            'normal_ratio': round(normal_ratio, 4),
            'neighbor_details': [
                {
                    'index': int(idx),
                    'distance': round(float(dist), 4),
                    'similarity': round(float(sim), 4),
                    'label': self.sample_library['labels'][idx]
                }
                for idx, dist, sim in zip(indices, distances, similarities)
            ]
        }
    
    def _rule_based_detect(self, ear_tag_data: Dict, aggressive: bool = False) -> Dict:
        temp = self._safe_float(ear_tag_data.get('temp', 38.5))
        heart_rate = self._safe_float(ear_tag_data.get('heart_rate', 80))
        blood_oxygen = self._safe_float(ear_tag_data.get('blood_oxygen', 96))
        sports_mark = self._safe_int(ear_tag_data.get('sports_mark', 1))
        
        abnormal_items = []
        is_abnormal = False
        
        # 体温检测
        if temp < 37.5:
            abnormal_items.append({'status': '体温偏低', 'value': f'{temp}°C'})
            is_abnormal = True
        elif temp > 40:
            abnormal_items.append({'status': '体温偏高', 'value': f'{temp}°C'})
            is_abnormal = True
        
        # 心率检测
        if heart_rate < 60:
            abnormal_items.append({'status': '心率偏低', 'value': f'{heart_rate} bpm'})
            is_abnormal = True
        elif heart_rate > 100:
            abnormal_items.append({'status': '心率偏高', 'value': f'{heart_rate} bpm'})
            is_abnormal = True
        
        # 血氧检测
        if blood_oxygen < 93:
            abnormal_items.append({'status': '血氧偏低', 'value': f'{blood_oxygen}%'})
            is_abnormal = True
        
        # 智能判断：结合时间上下文和生理状态
        hour = datetime.now().hour
        is_night_time = (hour < 6 or hour >= 18)  # 凌晨或夜间
        has_physiological_abnormal = (
            temp < 37.5 or temp > 40 or
            heart_rate < 60 or heart_rate > 100 or
            blood_oxygen < 93
        )

        if sports_mark == 0:
            # 静止状态的智能判断
            if is_night_time:
                # 夜间静止 = 正常休息，不报异常
                pass
            elif has_physiological_abnormal:
                # 白天但已有其他生理异常 → 静止是症状，不单独报"活动量偏低"
                # 让其他更严重的指标来描述问题
                pass

        elif sports_mark == 3:
            # 剧烈活动：无论白天还是夜间都需要关注
            if aggressive:
                # 有攻击/打斗行为 → 明确异常
                abnormal_items.append({'status': '检测到攻击/打斗行为', 'value': f'运动标记={sports_mark}(剧烈)+攻击'})
                is_abnormal = True
            elif is_night_time:
                # 夜间剧烈活动（无明确攻击）→ 可疑
                abnormal_items.append({'status': '夜间异常活跃', 'value': f'运动标记={sports_mark}'})
                is_abnormal = True
            else:
                # 白天剧烈活动（无明确攻击）→ 需要关注
                abnormal_items.append({'status': '异常活跃', 'value': f'运动标记={sports_mark}(剧烈)'})
                is_abnormal = True
        
        return {
            'is_abnormal': is_abnormal,
            'abnormal_items': abnormal_items,
            'abnormal_count': len(abnormal_items),
            'details': {
                'temp': temp,
                'heart_rate': heart_rate,
                'blood_oxygen': blood_oxygen,
                'sports_mark': sports_mark
            }
        }
    
    def _dual_detection(self, ear_tag_data: Dict, camera_data: Dict) -> Dict:
        
        start_time = datetime.now()
        
        # 规则引擎检测 
        aggressive = camera_data.get('aggressive_count', False)
        if isinstance(aggressive, str):
            aggressive = aggressive.lower() == 'true'
        rule_result = self._rule_based_detect(ear_tag_data, aggressive)
        
        # KNN智能分析
        # 准备数据用于KNN
        knn_input_data = dict(ear_tag_data)
        knn_input_data.update({
            'pig_num': camera_data.get('pig_num', 10),
            'eat_count': camera_data.get('eat_count', 0),
            'drink_count': camera_data.get('drink_count', 0),
            'aggressive_count': camera_data.get('aggressive_count', False)
        })
        
        knn_result = self._knn_predict(self._preprocess_and_fuse(knn_input_data))
        
        # ===== 综合判定结果 =====
        end_time = datetime.now()
        response_time_ms = (end_time - start_time).total_seconds() * 1000
        
        # 确定最终健康状态
        knn_health_level = knn_result.get('health_level', 'unknown')
        knn_is_normal = knn_result.get('is_normal', False)

        if rule_result['is_abnormal'] or not knn_is_normal:
            final_status = 'abnormal'

            # 组装异常描述
            status_parts = []
            status_parts.extend([item['status'] for item in rule_result['abnormal_items']])

            # 根据KNN健康级别决定是否报告"模式异常"
            if knn_health_level == 'low_similarity':
                # 相似度过低 → 真正的模式异常
                status_parts.append('模式异常')
            elif knn_health_level == 'abnormal_with_anomaly_neighbors':
                # 邻居中有异常样本 → 模式异常
                status_parts.append('模式异常')
            # else: 'slight_deviation' 或 'normal' → 不报告模式异常

            health_status = '、'.join(status_parts) if status_parts else '异常'
        else:
            final_status = 'normal'
            health_status = '正常'
        
        # 置信度评估
        if rule_result['is_abnormal'] and not knn_result.get('is_normal', False):
            confidence = 'high'      # 两级都判定异常 → 高置信度
        elif rule_result['is_abnormal'] or not knn_result.get('is_normal', False):
            confidence = 'medium'    # 只有一级判定异常 → 中置信度
        else:
            confidence = 'high'      # 两级都判定正常 → 高置信度
        
        result = {
            'timestamp': datetime.now().strftime('%Y-%m-%d %H:%M:%S'),
            'response_time_ms': round(response_time_ms, 2),
            
            # 最终结果
            'health_status': health_status,
            'final_status': final_status,
            'confidence': confidence,
            
            # 规则引擎结果
            'rule_result': {
                'is_abnormal': rule_result['is_abnormal'],
                'abnormal_count': rule_result['abnormal_count'],
                'abnormal_items': rule_result['abnormal_items'],
                'details': rule_result['details']
            },
            
            # KNN模型结果
            'knn_result': knn_result,
            
            # 元数据
            'detection_method': 'rule+knn_dual',
            'sample_library_size': len(self.sample_library['features'])
        }
        
        return result
    
    def on_ear_tag_mqtt_connect(self, client, userdata, flags, rc):
        if rc == 0:
            print("[OK] 耳标设备MQTT连接成功")
            self.ear_tag_mqtt_connected = True
            
            reply_topic = f"$sys/{self.ear_tag_config['product_id']}/{self.ear_tag_config['device_name']}/thing/property/post/reply"
            client.subscribe(reply_topic, qos=1)
        else:
            print(f"[FAIL] 耳标设备MQTT连接失败，返回码: {rc}")
            self.ear_tag_mqtt_connected = False
    
    def on_ear_tag_mqtt_disconnect(self, client, userdata, rc):
        if rc != 0:
            print(f"⚠ 耳标设备MQTT意外断开，返回码: {rc}")
        self.ear_tag_mqtt_connected = False
    
    def on_ear_tag_mqtt_message(self, client, userdata, msg):
        try:
            payload = msg.payload.decode('utf-8')
            data = json.loads(payload)
            
            if data.get("code") == 200 or data.get("code") == 0:
                print(f"  [OK] OneNet平台确认: 属性上传成功")
            else:
                print(f"  [FAIL] 平台返回错误: {data.get('msg', 'Unknown')}")
        except Exception as e:
            pass
    
    def connect_ear_tag_mqtt(self):
        print("\n正在连接耳标设备MQTT...")
        print(f"  服务器: {self.mqtt_server}")
        print(f"  设备: {self.ear_tag_config['device_name']}")

        try:
            # 先断开旧连接
            if self.ear_tag_mqtt_client is not None:
                print("  [INFO] 检测到旧连接，正在清理...")
                try:
                    self.ear_tag_mqtt_client.loop_stop()   # 停止后台循环
                    self.ear_tag_mqtt_client.disconnect()   # 断开连接
                except Exception as e:
                    print(f"  [WARN] 清理旧连接时出错: {e}")
                finally:
                    self.ear_tag_mqtt_client = None
                    self.ear_tag_mqtt_connected = False
                    import time
                    time.sleep(0.5)  # 等待资源释放

            # 创建新连接
            self.ear_tag_mqtt_client = mqtt.Client(client_id=self.ear_tag_config['device_name'])
            self.ear_tag_mqtt_client.username_pw_set(
                username=self.ear_tag_config['product_id'],
                password=self.ear_tag_config['token']
            )

            self.ear_tag_mqtt_client.on_connect = self.on_ear_tag_mqtt_connect
            self.ear_tag_mqtt_client.on_disconnect = self.on_ear_tag_mqtt_disconnect
            self.ear_tag_mqtt_client.on_message = self.on_ear_tag_mqtt_message

            self.ear_tag_mqtt_client.connect(self.mqtt_server, self.mqtt_port, 60)
            self.ear_tag_mqtt_client.loop_start()

            for i in range(10):
                if self.ear_tag_mqtt_connected:
                    return True
                import time
                time.sleep(0.5)

            print("[FAIL] MQTT连接超时")
            return False

        except Exception as e:
            print(f"[FAIL] MQTT连接异常: {e}")
            return False

    def on_health_status_mqtt_connect(self, client, userdata, flags, rc):
        if rc == 0:
            print("[OK] 健康状态设备MQTT连接成功")
            self.health_status_mqtt_connected = True

            reply_topic = f"$sys/{self.health_status_device_config['product_id']}/{self.health_status_device_config['device_name']}/thing/property/post/reply"
            client.subscribe(reply_topic, qos=1)
        else:
            print(f"[FAIL] 健康状态设备MQTT连接失败，返回码: {rc}")
            self.health_status_mqtt_connected = False

    def on_health_status_mqtt_disconnect(self, client, userdata, rc):
        if rc != 0:
            print(f"  [WARN] 健康状态设备MQTT意外断开，返回码: {rc}")
        self.health_status_mqtt_connected = False

    def on_health_status_mqtt_message(self, client, userdata, msg):
        try:
            payload = msg.payload.decode('utf-8')
            data = json.loads(payload)

            if data.get("code") == 200 or data.get("code") == 0:
                print(f"  [OK] OneNet平台确认: 属性上传成功")
            else:
                print(f"  [FAIL] 平台返回错误: {data.get('msg', 'Unknown')}")
        except Exception as e:
            pass

    def connect_health_status_mqtt(self):
        print("\n正在连接健康状态上传设备MQTT...")
        print(f"  服务器: {self.mqtt_server}")
        print(f"  设备: {self.health_status_device_config['device_name']}")

        try:
            # 先断开旧连接
            if self.health_status_mqtt_client is not None:
                print("  [INFO] 检测到旧连接，正在清理...")
                try:
                    self.health_status_mqtt_client.loop_stop()
                    self.health_status_mqtt_client.disconnect()
                except Exception as e:
                    print(f"  [WARN] 清理旧连接时出错: {e}")
                finally:
                    self.health_status_mqtt_client = None
                    self.health_status_mqtt_connected = False
                    import time
                    time.sleep(0.5)

            # 创建新连接
            self.health_status_mqtt_client = mqtt.Client(client_id=self.health_status_device_config['device_name'])
            self.health_status_mqtt_client.username_pw_set(
                username=self.health_status_device_config['product_id'],
                password=self.health_status_device_config['token']
            )

            self.health_status_mqtt_client.on_connect = self.on_health_status_mqtt_connect
            self.health_status_mqtt_client.on_disconnect = self.on_health_status_mqtt_disconnect
            self.health_status_mqtt_client.on_message = self.on_health_status_mqtt_message

            self.health_status_mqtt_client.connect(self.mqtt_server, self.mqtt_port, 60)
            self.health_status_mqtt_client.loop_start()

            for i in range(10):
                if self.health_status_mqtt_connected:
                    return True
                import time
                time.sleep(0.5)

            print("[FAIL] MQTT连接超时")
            return False

        except Exception as e:
            print(f"[FAIL] MQTT连接异常: {e}")
            return False
    
    def get_device_properties(self, device_name: str, product_id: str, token: str) -> Optional[Dict]:
        url = f"{self.base_url}/query-device-property"
        params = {"product_id": product_id, "device_name": device_name}
        headers = {"authorization": token}
        
        try:
            response = requests.get(url, params=params, headers=headers, timeout=10)
            
            if response.status_code == 200:
                data = response.json()
                
                if data.get("code") == 0 and data.get("data"):
                    properties = {}
                    for item in data["data"]:
                        identifier = item.get("identifier", "unknown")
                        value = item.get("value", None)
                        properties[identifier] = value
                    return properties
                else:
                    print(f"API错误: {data.get('msg', 'Unknown error')}")
                    return None
            else:
                print(f"HTTP错误: {response.status_code}")
                return None
                
        except Exception as e:
            print(f"请求异常: {e}")
            return None
    
    def upload_health_status_via_mqtt(self, health_status: str) -> bool:
        if not self.health_status_mqtt_connected or not self.health_status_mqtt_client:
            print("[FAIL] 健康状态设备MQTT未连接，无法上传")
            return False

        topic = f"$sys/{self.health_status_device_config['product_id']}/{self.health_status_device_config['device_name']}/thing/property/post"

        payload = json.dumps({
            "id": str(int(datetime.now().timestamp())),
            "version": "1.0",
            "params": {
                "health_status": {"value": health_status}
            }
        }, ensure_ascii=False)

        try:
            result = self.health_status_mqtt_client.publish(topic, payload, qos=1)
            
            if result.rc == mqtt.MQTT_ERR_SUCCESS:
                return True
            else:
                print(f"[FAIL] MQTT发布失败，错误码: {result.rc}")
                return False
        except Exception as e:
            print(f"[FAIL] 上传异常: {e}")
            return False
    
    # ========== 设备数据获取 ==========
    
    def get_camera_data(self) -> Optional[Dict]:
        print("\n获取摄像头数据...")
        properties = self.get_device_properties(
            self.camera_config['device_name'],
            self.camera_config['product_id'],
            self.camera_config['token']
        )
        
        if properties:
            print("摄像头数据获取成功:")
            print(f"  栏位ID: {properties.get('pig_stall_id', '--')}")
            print(f"  生猪数量: {properties.get('pig_num', '--')}")
            print(f"  采食猪数量: {properties.get('eat_count', '--')}")
            print(f"  饮水猪数量: {properties.get('drink_count', '--')}")
            print(f"  正常猪数量: {properties.get('normal_count', '--')}")
            print(f"  攻击性行为: {properties.get('aggressive_count', '--')}")
            print(f"  摄像头状态: {properties.get('camera_status', '--')}")
            return properties
        else:
            print("摄像头数据获取失败")
            return None
    
    def get_ear_tag_data(self) -> Optional[Dict]:
        print("\n获取耳标数据...")
        properties = self.get_device_properties(
            self.ear_tag_config['device_name'],
            self.ear_tag_config['product_id'],
            self.ear_tag_config['token']
        )
        
        if properties:
            print("耳标数据获取成功:")
            print(f"  猪ID: {properties.get('PigID', '--')}")
            print(f"  栏位ID: {properties.get('PIG_STALL_ID', '--')}")
            print(f"  体温: {properties.get('temp', '--')}°C")
            print(f"  心率: {properties.get('heart_rate', '--')} bpm")
            print(f"  血氧: {properties.get('blood_oxygen', '--')}%")
            print(f"  加速度均值: {properties.get('acc_avg', '--')}")
            print(f"  加速度峰值: {properties.get('acc_max', '--')}")
            print(f"  加速度方差: {properties.get('acc_var', '--')}")
            print(f"  运动标记: {properties.get('sports_mark', '--')}")
            print(f"  健康状态: {properties.get('health_status', '--')}")
            return properties
        else:
            print("耳标数据获取失败")
            return None
    
    # ========== 主监控方法 ==========
    
    def monitor(self):
        print("="*70)
        print("猪只监控系统 - KNN智能异常检测 v2.0")
        print("="*70)
        print("\n检测模式:")
        print("  [Level1] 规则引擎 (快速筛查)")
        print("  [Level2] KNN模型 (智能分析)")
        print("="*70)

        # 连接健康状态上传设备MQTT（pig_000_sta）
        if not self.connect_health_status_mqtt():
            print("\n[FAIL] 无法连接健康状态上传设备MQTT，健康状态上传功能不可用")
        
        camera_data = self.get_camera_data()
        ear_tag_data = self.get_ear_tag_data()
        
        if camera_data and ear_tag_data:
            print("\n" + "="*70)
            print("数据整合分析")
            print("="*70)
            
            # 栏位匹配检查
            camera_stall = camera_data.get('pig_stall_id', '--')
            ear_tag_stall = ear_tag_data.get('PIG_STALL_ID', '--')
            
            print(f"\n栏位匹配检查:")
            print(f"  摄像头栏位: {camera_stall}")
            print(f"  耳标栏位: {ear_tag_stall}")
            
            if camera_stall == ear_tag_stall:
                print("  [OK] 栏位匹配成功")
            else:
                print("  [FAIL] 栏位不匹配，请检查设备配置")
            
            # 执行双重检测
            print("\n" + "="*70)
            print("执行双重检测...")
            print("="*70)
            
            detection_result = self._dual_detection(ear_tag_data, camera_data)
            
            # 显示检测结果
            print(f"\n{'='*70}")
            print("检测结果报告")
            print(f"{'='*70}")
            
            print(f"  响应时间: {detection_result['response_time_ms']} ms")
            print(f"  最终状态: {detection_result['final_status'].upper()}")
            print(f"  置信度: {detection_result['confidence']}")
            print(f"  健康状态: {detection_result['health_status']}")
            
            # 显示规则引擎结果
            rule = detection_result['rule_result']
            print(f"\n--- 规则引擎结果 ---")
            if rule['is_abnormal']:
                print(f"  [WARN] 发现 {rule['abnormal_count']} 项指标异常:")
                for item in rule['abnormal_items']:
                    print(f"     ⚠ {item['status']}: {item['value']}")
            else:
                print(f"  [OK] 所有单项指标在正常范围内")
            
            # 显示KNN分析结果
            knn = detection_result['knn_result']
            print(f"\n--- KNN智能分析 ---")
            if knn.get('status') == 'success':
                print(f"  相似度得分: {knn['similarity_score']} (阈值: {self.similarity_threshold})")
                print(f"  正常邻居比例: {knn['normal_ratio']} (阈值: {self.normal_ratio_threshold})")
                print(f"  健康级别: {knn.get('health_level', 'unknown')}")
                print(f"  样本库大小: {detection_result['sample_library_size']} 个样本")

                health_level = knn.get('health_level', 'unknown')
                if health_level == 'normal':
                    print(f"  [OK] KNN判定: 完全正常 (与正常样本高度匹配)")
                elif health_level == 'slight_deviation':
                    print(f"  [OK] KNN判定: 基本正常 (模式健康，略有偏差)")
                else:
                    print(f"  ⚠ KNN判定: 可能存在异常")
                    
                print(f"\n  最近邻居详情:")
                for neighbor in knn['neighbor_details']:
                    label_icon = "✓" if neighbor['label'] == 'normal' else "⚠"
                    print(f"     {label_icon} #{neighbor['index']:02d} | "
                          f"距离:{neighbor['distance']:.3f} | "
                          f"相似度:{neighbor['similarity']:.3f} | "
                          f"{neighbor['label']}")
            else:
                print(f"  ⚠ {knn.get('message', 'KNN分析失败')}")
            
            # 上传到OneNet
            print(f"\n{'='*70}")
            print("上传健康状态到OneNet平台")
            print(f"{'='*70}")
            
            success = self.upload_health_status_via_mqtt(detection_result['health_status'])
            
            if success:
                print(f"\n✅ 上传成功! OneNet平台已更新:")
                print(f"   health_status = '{detection_result['health_status']}'")
            
            # 显示群体行为指标
            print(f"\n群体行为指标:")
            pig_num = camera_data.get('pig_num', 0)
            eat_count = camera_data.get('eat_count', 0)
            drink_count = camera_data.get('drink_count', 0)
            normal_count = camera_data.get('normal_count', 0)
            aggressive = camera_data.get('aggressive_count', False)
            
            try:
                pig_num = int(pig_num) if pig_num is not None else 0
                eat_count = int(eat_count) if eat_count is not None else 0
                drink_count = int(drink_count) if drink_count is not None else 0
                normal_count = int(normal_count) if normal_count is not None else 0
                
                if pig_num and pig_num > 0:
                    eat_ratio = eat_count / pig_num * 100
                    drink_ratio = drink_count / pig_num * 100
                    normal_ratio = normal_count / pig_num * 100
                    
                    print(f"  采食比例: {eat_ratio:.1f}%")
                    print(f"  饮水比例: {drink_ratio:.1f}%")
                    print(f"  正常比例: {normal_ratio:.1f}%")
                    
                    if isinstance(aggressive, str):
                        aggressive_flag = aggressive.lower() == 'true'
                    elif isinstance(aggressive, bool):
                        aggressive_flag = aggressive
                    else:
                        aggressive_flag = False
                    
                    if aggressive_flag:
                        print(f"  ⚠ 检测到攻击性行为!")
                    else:
                        print(f"  攻击性行为: 无 ✓")
            except (ValueError, TypeError) as e:
                print(f"  群体数据格式错误: {e}")
            
            return {
                'camera_data': camera_data,
                'ear_tag_data': ear_tag_data,
                'detection_result': detection_result,
                'upload_success': success,
                'timestamp': datetime.now().strftime('%Y-%m-%d %H:%M:%S')
            }
        else:
            print("\n数据获取不完整，无法进行分析")
            return None
    
    @staticmethod
    def _safe_float(value, default=0.0):
        try:
            return float(value)
        except (ValueError, TypeError):
            return default
    
    @staticmethod
    def _safe_int(value, default=0):
        try:
            return int(float(value))
        except (ValueError, TypeError):
            return default
    
    def cleanup(self):
        """清理MQTT连接资源"""
        # 只清理健康状态上传设备连接
        if self.health_status_mqtt_client is not None:
            try:
                self.health_status_mqtt_client.loop_stop()
                self.health_status_mqtt_client.disconnect()
                print("[OK] 健康状态设备MQTT已断开")
            except Exception as e:
                print(f"[WARN] 断开MQTT时出错: {e}")
            finally:
                self.health_status_mqtt_client = None
                self.health_status_mqtt_connected = False


def main():
    import time

    system = IntegratedPigMonitoringSystem()

    print("\n" + "="*70)
    print("  猪只健康智能监测系统 - 自动监控模式")
    print(f"  监控间隔: 10秒")
    print(f"  按 Ctrl+C 停止监控")
    print("="*70)

    cycle_count = 0

    try:
        while True:
            cycle_count += 1
            current_time = datetime.now().strftime("%Y-%m-%d %H:%M:%S")

            print("\n" + "="*70)
            print(f"  [第{cycle_count}次检测] {current_time}")
            print("="*70)

            start_time = time.time()

            result = system.monitor()

            elapsed_time = time.time() - start_time

            print(f"\n  [INFO] 本次检测耗时: {elapsed_time:.2f}秒")
            print(f"\n  [INFO] 等待10秒后进行下一次检测...")
            print("-"*70)

            time.sleep(20)

    except KeyboardInterrupt:
        print("\n\n" + "="*70)
        print("  [STOP] 用户中断，停止监控系统")
        print(f"  总共完成 {cycle_count} 次检测")
        print("="*70)
    except Exception as e:
        print(f"\n[ERROR] 监控过程出错: {e}")
        import traceback
        traceback.print_exc()
    finally:
        system.cleanup()
        print("\n[OK] 系统已安全退出")


if __name__ == "__main__":
    main()
