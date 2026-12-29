import io.netty.bootstrap.ServerBootstrap;
import io.netty.channel.Channel;
import io.netty.channel.ChannelHandlerContext;
import io.netty.channel.ChannelInboundHandlerAdapter;
import io.netty.channel.ChannelInitializer;
import io.netty.channel.EventLoopGroup;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.SocketChannel;
import io.netty.channel.socket.nio.NioServerSocketChannel;

import java.io.InputStream;
import java.net.InetSocketAddress;
import java.net.Socket;

// Real Netty 4.1 echo server: binds a TCP port, echoes one payload through a
// Netty pipeline, then shuts the event loops down cleanly.
public class NettyEchoServer {
  public static void main(String[] args) throws Exception {
    EventLoopGroup boss = new NioEventLoopGroup(1);
    EventLoopGroup workers = new NioEventLoopGroup(1);
    try {
      ServerBootstrap bootstrap = new ServerBootstrap();
      bootstrap.group(boss, workers)
          .channel(NioServerSocketChannel.class)
          .childHandler(new ChannelInitializer<SocketChannel>() {
            protected void initChannel(SocketChannel ch) {
              ch.pipeline().addLast(new ChannelInboundHandlerAdapter() {
                public void channelRead(ChannelHandlerContext ctx, Object msg) {
                  ctx.write(msg);
                }

                public void channelReadComplete(ChannelHandlerContext ctx) {
                  ctx.flush();
                }
              });
            }
          });
      Channel server = bootstrap.bind("127.0.0.1", 0).sync().channel();
      int port = ((InetSocketAddress) server.localAddress()).getPort();
      Socket socket = new Socket("127.0.0.1", port);
      socket.getOutputStream().write("hello-netty".getBytes("UTF-8"));
      socket.getOutputStream().flush();
      InputStream in = socket.getInputStream();
      byte[] buf = new byte[64];
      int n = in.read(buf);
      System.out.println("echo=" + new String(buf, 0, n, "UTF-8") + ",port=" + (port > 0));
      socket.close();
      server.close().sync();
    } finally {
      boss.shutdownGracefully().sync();
      workers.shutdownGracefully().sync();
    }
  }
}
