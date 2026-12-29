import net from "node:net";
const reply="HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 5\r\nConnection: keep-alive\r\n\r\nhello";
net.createServer(s=>{
 let b="";
 s.on("error",()=>{});
 s.on("data",chunk=>{
  b+=chunk.toString("latin1");
  if(b.length>8192)return s.destroy();
  if(b.includes("\r\n\r\n")){
   if(!b.startsWith("GET / HTTP/1.1\r\n"))return s.destroy();
   s.write(reply);b="";
  }
 });
}).listen(Number(process.argv[2]),"127.0.0.1");
