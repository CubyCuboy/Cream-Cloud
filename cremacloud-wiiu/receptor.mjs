import { createServer } from "node:http";
import { writeFile } from "node:fs/promises";

const server = createServer(async (req, res) => {
  if (req.method !== "POST" || req.url !== "/wiiu/test") {
    res.writeHead(404).end();
    return;
  }

  const chunks = [];
  let size = 0;
  try {
    for await (const chunk of req) {
      size += chunk.length;
      if (size > 4096) {
        res.writeHead(413).end();
        return;
      }
      chunks.push(chunk);
    }

    if (size === 0) {
      res.writeHead(400).end();
      return;
    }

    await writeFile("prueba-desde-wiiu.txt", Buffer.concat(chunks), { flag: "wx" });
    console.log(`Recibidos ${size} bytes desde ${req.socket.remoteAddress}`);
    res.writeHead(201).end("Recibido");
  } catch (error) {
    res.writeHead(error.code === "EEXIST" ? 409 : 500).end();
  }
});

server.requestTimeout = 5000;
server.listen(8765, "0.0.0.0", () => console.log("Escuchando en el puerto 8765"));