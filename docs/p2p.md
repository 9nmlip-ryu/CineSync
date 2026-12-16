# 浏览器扩展独立建房：验证能否复用 IPFS 公共节点建立 WebRTC 连接

请协作方先验证一个问题：两台处于不同网络的电脑，只装 Chrome / Edge 扩展，能否通过邀请链接建房、加入并双向收发 JSON，无需启动桌面端、安装 IPFS、配置端口映射或自建常驻服务？

### 代码入口
- [extension/background.js](https://github.com/9nmlip-ryu/CineSync/blob/main/extension/background.js) 中的 beginCloud 负责建房，connectCloud 建立 WebSocket，roomMessage 处理房间状态、心跳和校时。
- [server/src/room.js](https://github.com/9nmlip-ryu/CineSync/blob/main/server/src/room.js) 和 [server/src/server.js](https://github.com/9nmlip-ryu/CineSync/blob/main/server/src/server.js) 用于了解现有服务端职责。请指出去掉服务器后，由谁维护成员、主控、消息顺序和时间基准。

### 分工
协作方负责发现、信令、NAT 穿透和中继验证。请区分能直接使用的 IPFS 公共节点与需要另行部署的 libp2p 节点，列出依赖、限制和费用。项目方负责播放器、同步算法、界面和最终接入。先做独立 demo，保留现有 WebSocket 路径。

### 验证与交付
1. 先测两人，建议家庭宽带和手机热点各一端。A 创建邀请，B 加入，双方各发送一条带序号的 JSON 并收到确认。无需传视频，目标规模为 2～8 人。
2. 记录实际使用的服务、连接是直连还是中继，以及直连失败时的表现。未实测的场景请标明。不要公开真实邀请密钥或私人 IP。
3. 请在 PR 描述中附上可行性结论、复现步骤、测试结果及 demo 分支或 PR。若公共节点无法完成某一步，请说明卡点和最小自建需求。
