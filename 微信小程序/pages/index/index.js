// index.js
Page({
    data: {
        pigIdIndex: 0,
        pigIdList: ["000", "001"],
        PigID: "000",
        temp: "--",
        heart_rate: "--",
        blood_oxygen: "--",
        acc_avg: "--",
        acc_max: "--",
        acc_total: "--",
        acc_var: "--",
        sports_mark: "--",
        health_status: "正常",
        stallIdIndex: 0,
        stallIdList: ["YL1010", "YL1011"],
        pig_stall_id: "YL1010",
        pig_num: "--",
        normal_count: "--",
        eat_count: "--",
        drink_count: "--",
        camera_status: "--",
        aggressive_count: "--",
        unreadAlarmCount: 0,
        hasAlarm: false
    },

    deviceConfigs: {
        pig: {
            "000": {
                authorization: "version=2018-10-31&res=products%2Ff9Y7QNy2dY%2Fdevices%2Fble_receiver&et=1797741087&method=md5&sign=nZNkXQxV%2Br%2B%2F9WHu0%2BJ4GA%3D%3D",
                product_id: "f9Y7QNy2dY",
                device_name: "ble_receiver"
            },
            "001": {
                authorization: "version=2018-10-31&res=products%2Ff9Y7QNy2dY%2Fdevices%2Fpig_001&et=1797741087&method=md5&sign=hWBmmDH2r70y3yo%2BsVRg7A%3D%3D",
                product_id: "f9Y7QNy2dY",
                device_name: "pig_001"
            }
        },
        healthStatus: {
            authorization: "version=2018-10-31&res=products%2Ff9Y7QNy2dY%2Fdevices%2Fpig_000_sta&et=1797731360&method=md5&sign=mVyCD6RfKMiMihMP5OmffA%3D%3D",
            product_id: "f9Y7QNy2dY",
            device_name: "pig_000_sta"
        },
        stall: {
            "YL1010": {
                authorization: "version=2018-10-31&res=products%2FEIg32r86r2%2Fdevices%2Fpig_camera&et=1797741087&method=md5&sign=UWFUtrRAAz%2FPa%2FX49cnGTg%3D%3D",
                product_id: "EIg32r86r2",
                device_name: "pig_camera"
            },
            "YL1011": {
                authorization: "version=2018-10-31&res=products%2FEIg32r86r2%2Fdevices%2Fpig_stall_yl1011&et=1797741087&method=md5&sign=NG6yk%2FKbXGeRth4U9tXAww%3D%3D",
                product_id: "EIg32r86r2",
                device_name: "pig_stall_yl1011"
            }
        }
    },

    getPigConfig: function() {
        return this.deviceConfigs.pig[this.data.PigID] || this.deviceConfigs.pig["000"];
    },

    getStallConfig: function() {
        return this.deviceConfigs.stall[this.data.pig_stall_id] || this.deviceConfigs.stall["YL1010"];
    },

    onPigIdChange: function(e) {
        var index = e.detail.value;
        var newId = this.data.pigIdList[index];
        this.setData({
            pigIdIndex: index,
            PigID: newId
        });
        this.Onenet_GetInfo();
        this.Onenet_GetHealthStatus();
    },

    onStallIdChange: function(e) {
        var index = e.detail.value;
        var newId = this.data.stallIdList[index];
        this.setData({
            stallIdIndex: index,
            pig_stall_id: newId,
            pig_num: "--",
            normal_count: "--",
            eat_count: "--",
            drink_count: "--",
            camera_status: "--",
            aggressive_count: "--"
        });
        this.Onenet_GetStallInfo();
    },

    parseHealthStatus: function(statusVal) {
        if (!statusVal || statusVal === "正常" || statusVal === "--") {
            return { isNormal: true, alarms: [] };
        }
        var alarms = statusVal.split(/[,、，;；]/).filter(function(s) { return s.trim(); });
        return {
            isNormal: alarms.length === 0,
            alarms: alarms.map(function(a) { return a.trim(); })
        };
    },

    checkAndSaveAlarm: function(pigId, statusVal) {
        console.log("=== 报警检测 ===", "猪只ID:", pigId, "健康状态:", statusVal);
        var result = this.parseHealthStatus(statusVal);
        console.log("解析结果:", result);
        if (result.isNormal) {
            console.log("状态正常，不报警");
            return;
        }

        var alarms = wx.getStorageSync('alarms') || [];
        var now = new Date();
        var timeStr = now.getFullYear() + "-" + String(now.getMonth() + 1).padStart(2, '0') + "-" + String(now.getDate()).padStart(2, '0') + " " + String(now.getHours()).padStart(2, '0') + ":" + String(now.getMinutes()).padStart(2, '0') + ":" + String(now.getSeconds()).padStart(2, '0');
        var fifteenMinAgo = new Date(now.getTime() - 3 * 60 * 1000); /*-AI辅助生成：GLM5.0, 2026-4-30*/

        for (var i = 0; i < result.alarms.length; i++) {
            var alarmType = result.alarms[i];
            
            var existUnread = null;
            for (var j = 0; j < alarms.length; j++) {
                if (alarms[j].pigId === pigId && alarms[j].type === alarmType && !alarms[j].handled) {
                    existUnread = alarms[j];
                    break;
                }
            }
            if (existUnread) {
                console.log("已存在未读报警:", alarmType, "跳过");
                continue;
            }

            var recentHandled = null;
            for (var k = 0; k < alarms.length; k++) {
                if (alarms[k].pigId === pigId && alarms[k].type === alarmType && alarms[k].handled) {
                    recentHandled = alarms[k];
                    break;
                }
            }
            if (recentHandled) {
                var handleTime = new Date(recentHandled.handleTime.replace(/-/g, '/'));
                console.log("已知晓记录:", alarmType, "知晓时间:", recentHandled.handleTime, "15分钟内?", handleTime > fifteenMinAgo);
                if (handleTime > fifteenMinAgo) continue;
            }

            console.log("生成新报警:", alarmType);
            alarms.unshift({
                id: Date.now() + Math.random(),
                pigId: pigId,
                type: alarmType,
                status: statusVal,
                time: timeStr,
                handled: false,
                handleTime: ''
            });
        }

        wx.setStorageSync('alarms', alarms);
        var unreadCount = 0;
        for (var m = 0; m < alarms.length; m++) {
            if (!alarms[m].handled) unreadCount++;
        }
        this.setData({ unreadAlarmCount: unreadCount, hasAlarm: unreadCount > 0 });
        console.log("未读报警数:", unreadCount);
    },

    goToAlarm: function() {
        wx.navigateTo({ url: '/pages/alarm/alarm' });
    }, /*-AI辅助生成：GLM5.0, 2026-4-30*/

    Onenet_GetInfo: function() {
        var config = this.getPigConfig();
        var url = "https://iot-api.heclouds.com/thingmodel/query-device-property?product_id=" + config.product_id + "&device_name=" + config.device_name;
        var that = this;
        wx.request({
            url: url,
            header: {
                'authorization': config.authorization
            },
            method: "GET",
            timeout: 20000,
            success: function(e) {
                console.log("耳标数据[" + config.device_name + "]:", e);
                if (e.data && e.data.data) {
                    var dataMap = {};
                    for (var i = 0; i < e.data.data.length; i++) {
                        dataMap[e.data.data[i].identifier] = e.data.data[i].value;
                    }
                    that.setData({
                        temp: dataMap.temp || "--",
                        heart_rate: dataMap.heart_rate || "--",
                        blood_oxygen: dataMap.blood_oxygen || "--",
                        acc_avg: dataMap.acc_avg || "--",
                        acc_max: dataMap.acc_max || "--",
                        acc_total: dataMap.acc_total || "--",
                        acc_var: dataMap.acc_var || "--",
                        sports_mark: dataMap.sports_mark || "--"
                    });
                }
            },
            fail: function(err) {
                console.log("耳标数据请求失败[" + config.device_name + "]:", err);
            }
        })
    },

    Onenet_GetHealthStatus: function() {
        if (this.data.PigID !== "000") {
            this.setData({ health_status: "正常" });
            return;
        }

        var config = this.deviceConfigs.healthStatus;
        var url = "https://iot-api.heclouds.com/thingmodel/query-device-property?product_id=" + config.product_id + "&device_name=" + config.device_name;
        var that = this;
        wx.request({
            url: url,
            header: {
                'authorization': config.authorization
            },
            method: "GET",
            timeout: 20000,
            success: function(e) {
                console.log("健康状态数据[" + config.device_name + "]:", e);
                if (e.data && e.data.data) {
                    var dataMap = {};
                    for (var i = 0; i < e.data.data.length; i++) {
                        dataMap[e.data.data[i].identifier] = e.data.data[i].value;
                    }
                    var hs = dataMap.health_status || "正常";
                    that.setData({ health_status: hs });
                    that.checkAndSaveAlarm(that.data.PigID, hs);
                }
            },
            fail: function(err) {
                console.log("健康状态请求失败[" + config.device_name + "]:", err);
            }
        })
    },

    Onenet_GetStallInfo: function() {
        var config = this.getStallConfig();
        var url = "https://iot-api.heclouds.com/thingmodel/query-device-property?product_id=" + config.product_id + "&device_name=" + config.device_name;
        console.log("=== 请求栏位数据 ===", "设备:", config.device_name, "URL:", url);
        var that = this;
        wx.request({
            url: url,
            header: {
                'authorization': config.authorization
            },
            method: "GET",
            timeout: 20000,
            success: function(e) {
                console.log("栏位数据[" + config.device_name + "] 响应:", JSON.stringify(e.data));
                if (e.data && e.data.data) {
                    var dataMap = {};
                    for (var i = 0; i < e.data.data.length; i++) {
                        dataMap[e.data.data[i].identifier] = e.data.data[i].value;
                        console.log("  ", e.data.data[i].identifier, "=", e.data.data[i].value);
                    }
                    console.log("=== 更新栏位显示 ===", {
                        pig_num: dataMap.pig_num,
                        normal_count: dataMap.normal_count,
                        eat_count: dataMap.eat_count,
                        drink_count: dataMap.drink_count,
                        camera_status: dataMap.camera_status,
                        aggressive_count: dataMap.aggressive_count
                    });
                    var camStatus = dataMap.camera_status;
                    var aggStatus = dataMap.aggressive_count;
                    var isAggressive = (aggStatus === "true" || aggStatus === true);
                    that.setData({
                        pig_num: dataMap.pig_num || "--",
                        normal_count: dataMap.normal_count || "--",
                        eat_count: dataMap.eat_count || "--",
                        drink_count: dataMap.drink_count || "--",
                        camera_status: (camStatus === "true" || camStatus === true) ? "正常" : "异常",
                        aggressive_count: isAggressive ? "存在攻击行为" : "正常"
                    });

                    if (isAggressive) {
                        console.log("=== 检测到攻击性行为 ===", "栏位:", that.data.pig_stall_id);
                        that.checkAndSaveAlarm("栏位-" + that.data.pig_stall_id, "攻击性行为");
                    }
                } else {
                    console.log("!!! 栏位数据为空 !!!", e.data);
                }
            },
            fail: function(err) {
                console.log("栏位数据请求失败[" + config.device_name + "]:", err);
            }
        })
    },

    onLoad: function() {
        this.Onenet_GetInfo();
        this.Onenet_GetHealthStatus();
        this.Onenet_GetStallInfo();
        var that = this;
        setInterval(function() {
            that.Onenet_GetInfo();
            that.Onenet_GetHealthStatus();
            that.Onenet_GetStallInfo();
        }, 7000);

        var alarms = wx.getStorageSync('alarms') || [];
        var unreadCount = 0;
        for (var i = 0; i < alarms.length; i++) {
            if (!alarms[i].handled) unreadCount++;
        }
        this.setData({ unreadAlarmCount: unreadCount, hasAlarm: unreadCount > 0 });
    },

    onShow: function() {
        var alarms = wx.getStorageSync('alarms') || [];
        var unreadCount = 0;
        for (var i = 0; i < alarms.length; i++) {
            if (!alarms[i].handled) unreadCount++;
        }
        this.setData({ unreadAlarmCount: unreadCount, hasAlarm: unreadCount > 0 });
    }
})
