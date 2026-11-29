# Digital Closet Service

API C++17 con Drogon para el armario digital de Mirage (prendas, imágenes privadas y los
tres endpoints que consume Recommendation). Supabase aporta PostgreSQL, Auth y Storage.

- Diseño, modelo y decisiones: [DIGITAL_CLOSET.md](DIGITAL_CLOSET.md)
- Contrato con Recommendation: `DIGITAL_CLOSET_RECOMMENDATION_CONTRACT.md` v1.0.1
- Migraciones: `supabase/migrations/` (se aplican en la base propia del servicio, no en la de IAM)

## Desarrollo local

Requisitos: Visual Studio con herramientas C++ x64, CMake, Ninja y Drogon con vcpkg
(`x64-windows`). Desde una consola de desarrollo x64:

```powershell
cmake --preset x64-debug -DCMAKE_TOOLCHAIN_FILE=C:/dev/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build out/build/x64-debug-vcpkg
Copy-Item .env.example .env   # completar las cuatro variables
```

El servidor escucha en `http://127.0.0.1:8081` (`/health`, `/api/v1/garments`). Usa dos
proyectos de Supabase: el suyo (`SUPABASE_URL` + `SUPABASE_SECRET_KEY`, clave solo del
servidor, nunca en git) y el de IAM (`IAM_SUPABASE_URL` + `IAM_SUPABASE_PUBLISHABLE_KEY`),
solo para validar a quién pertenece el token. No necesita la contraseña de PostgreSQL.

Pruebas del dominio: `out/build/x64-debug-vcpkg/garment-domain-tests.exe`.

## Generación de looks con IA (dentro del servicio)

`visualization/` pone 1 a 3 prendas del usuario sobre su foto con Cloudflare Workers AI
(FLUX.2 klein). Es parte de este mismo servicio, en el puerto 8081: no hay otro proceso que
encender. Obtiene las prendas con el propio repositorio del armario (URLs firmadas de 5
minutos) y la foto de la persona de la petición o, si no viene, del avatar guardado en IAM,
siempre con el token del usuario. Necesita `CF_ACCOUNT_ID` y `CF_API_TOKEN` en `.env`
(sin ellos, un look falla con `PROVIDER_NOT_CONFIGURED`).

Rutas: `POST /api/v1/outfit-visualizations` (202; `garment_ids`, `recommendation_id` y
`person_photo` opcionales), `GET /api/v1/outfit-visualizations/{id}` y `GET .../{id}/image`
(PNG cuando está `READY`). Los trabajos viven en memoria: se pierden al reiniciar el servicio.

- Las fotos (JPEG o PNG; WebP no, ver `visualization/domain/ImageTools.h`) se reducen a
  menos de 512 px con las cabeceras `stb` de `third_party/stb/` (dominio público, incluidas en
  el repositorio: no hay nada que instalar).
- Pruebas: `visualization-tests.exe` (imágenes, prompt y trabajos, sin red).
- Prueba real contra Cloudflare, sin app ni sesión:
  `visualization-smoke.exe out.png persona.jpg top:polo.jpg bottom:pantalon.jpg footwear:botas.jpg`
  (con `CF_ACCOUNT_ID` y `CF_API_TOKEN` en el entorno).

## Estado

Hecho: administración de prendas y los endpoints del contrato (`GET /garments`,
`POST /garments/resolve`, `GET /garments/{id}/image-access`).
Pendiente: escaneo de prendas con IA, límite de peticiones, Swagger, outfits guardados y
generación de imágenes.
