// alarm.js
Page({
    data: {
        currentTab: 0,
        tabs: ["未读报警", "已知晓"],
        unreadAlarms: [],
        handledAlarms: []
    },

    switchTab(e) {
        this.setData({ currentTab: e.currentTarget.dataset.index });
    },

    viewDetail(e) {
        const id = e.currentTarget.dataset.id;
        let alarms = wx.getStorageSync('alarms') || [];
        
        let alarm = null;
        for (let i = 0; i < alarms.length; i++) {
            if (String(alarms[i].id) === String(id)) {
                alarm = alarms[i];
                break;
            }
        }
        
        if (alarm) {
            wx.setStorageSync('currentAlarm', alarm);
            
            try {
                const dataStr = encodeURIComponent(JSON.stringify(alarm));
                wx.navigateTo({ 
                    url: '/pages/alarmDetail/alarmDetail?data=' + dataStr 
                });
            } catch(e) {
                wx.navigateTo({ 
                    url: '/pages/alarmDetail/alarmDetail' 
                });
            }
        } else {
            wx.showToast({ title: '记录不存在', icon: 'none' });
        }
    },

    loadAlarms() {
        let alarms = wx.getStorageSync('alarms') || [];
        this.setData({
            unreadAlarms: alarms.filter(a => !a.handled),
            handledAlarms: alarms.filter(a => a.handled).reverse()
        });
    },

    onLoad() {
        this.loadAlarms();
    },

    onShow() {
        this.loadAlarms();
    }
})
