// alarmDetail.js
Page({
    data: {
        alarm: null,
        loading: false
    },

    handleAlarm() {
        if (this.data.loading) return;
        this.setData({ loading: true });

        const alarm = this.data.alarm;
        if (!alarm) {
            wx.showToast({ title: '数据异常', icon: 'none' });
            this.setData({ loading: false });
            return;
        }

        let alarms = wx.getStorageSync('alarms') || [];
        
        let target = null;
        let targetIdx = -1;
        
        for (let i = 0; i < alarms.length; i++) {
            const a = alarms[i];
            if (a.type === alarm.type && a.pigId === alarm.pigId && !a.handled) {
                target = a;
                targetIdx = i;
                break;
            }
        }

        if (target) {
            const now = new Date();
            target.handled = true;
            target.handleTime = `${now.getFullYear()}-${String(now.getMonth() + 1).padStart(2, '0')}-${String(now.getDate()).padStart(2, '0')} ${String(now.getHours()).padStart(2, '0')}:${String(now.getMinutes()).padStart(2, '0')}`;
            
            try {
                wx.setStorageSync('alarms', alarms);
                
                const unreadCount = alarms.filter(a => !a.handled).length;
                wx.setStorageSync('unreadAlarmCount', unreadCount);
                wx.setStorageSync('hasAlarm', unreadCount > 0);

                wx.showToast({ title: '已知晓', icon: 'success' });
                setTimeout(() => { 
                    wx.navigateBack(); 
                }, 1200);
            } catch (e) {
                console.error("存储失败:", e);
                wx.showToast({ title: '操作失败', icon: 'none' });
                this.setData({ loading: false });
            }
        } else {
            wx.showToast({ title: '该报警已处理', icon: 'none' });
            this.setData({ loading: false });
        }
    },

    onLoad(options) {
        let alarm = null;

        if (options && options.data) {
            try {
                alarm = JSON.parse(decodeURIComponent(options.data));
            } catch(e) {}
        }

        if (!alarm) {
            alarm = wx.getStorageSync('currentAlarm');
        }

        if (alarm) {
            this.setData({ alarm: alarm });
        }
    }
})
