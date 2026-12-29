const hostname="127.0.0.1";
const headers={"Content-Type":"text/plain","Content-Length":"5"};
const fetch=()=>new Response("hello",{headers});
if(globalThis.Deno) Deno.serve({hostname,port:Number(Deno.args[0])},fetch);
else if(globalThis.Bun) Bun.serve({hostname,port:Number(process.argv[2]),fetch});
else {
 const {createServer}=await import("node:http");
 createServer((req,res)=>{res.writeHead(200,headers);res.end("hello")}).listen(Number(process.argv[2]),hostname);
}
