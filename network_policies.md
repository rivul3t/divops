# Сетевая конфигурация и разграничение доступа

## 1. Общая схема

```
Интернет ──► :80 Traefik (Ingress, ingressClassName: traefik)
               ├─ /         ─► frontend (nginx)
               │                ├─ статика (/)
               │                └─ reverse proxy /logic/ -> tsu-vps-service:8080 (backend)
               └─ /grafana  ─► grafana:3000

Внутри кластера (namespace vpshub, все Service типа ClusterIP):
  backend -> postgres:5432
  postgres-backup (CronJob) -> postgres:5432
  grafana -> prometheus:9090, loki:3100
  prometheus -> backend:8080/metrics, kubelet (cAdvisor), node-exporter:9100
  alloy -> Kubernetes API (чтение логов подов), loki:3100
```

Кластер: k3s, 3 ноды (2 CPU, 4 ГБ RAM), Ingress-контроллер Traefik.
Все компоненты работают в namespace `vpshub`.

## 2. Сетевая конфигурация

| Компонент | Тип Service | Порт | Доступ снаружи |
|---|---|---|---|
| frontend (nginx) | ClusterIP | 80 | да, через Ingress, путь `/` |
| backend (`tsu-vps-service`) | ClusterIP | 8080 | только через nginx, путь `/logic/` |
| grafana | ClusterIP | 3000 | да, через Ingress, путь `/grafana` |
| postgres | ClusterIP | 5432 | нет |
| prometheus | ClusterIP | 9090 | нет |
| loki | ClusterIP | 3100 | нет |
| alloy | без Service | - | нет |
| node-exporter | без Service, hostNetwork | 9100 на каждой ноде | нет |

Принципы:
- Единственная внешняя точка входа это Traefik на порту 80.
- У backend нет собственного Ingress. Nginx фронтенда проксирует на него только путь `/logic/`, а `/metrics` и прочие пути наружу не проксируются.
- У Postgres нет NodePort, LoadBalancer, Ingress и `hostPort`, то есть внешнего пути к БД не существует.
- Prometheus и Loki не имеют Ingress и доступны только по внутренним DNS-именам.
- Пароли хранятся в Secret (`postgres-secret`, `grafana-admin`) и в git не попадают (`*.env` в `.gitignore`).

Манифесты: `k8s/` (приложение), `k8s/monitoring/` (мониторинг). Применяются через kustomize.

## 3. Правила доступа

| Источник | Назначение | Порт | Разрешено | Чем обеспечено |
|---|---|---|---|---|
| Интернет | Traefik, затем frontend | 80 | да | Ingress `/` |
| Интернет | backend через nginx | 80, путь `/logic/` | да | `location /logic/` в nginx |
| Интернет | grafana | 80, путь `/grafana` | да | Ingress, вход по логину и паролю |
| Интернет | backend напрямую, `/metrics` | 8080 | **нет** | нет Ingress/NodePort, nginx не проксирует |
| Интернет | postgres | 5432 | **нет** | Service ClusterIP, нет Ingress/NodePort/hostPort |
| Интернет | prometheus, loki | 9090, 3100 | **нет** | Service ClusterIP, нет Ingress |
| frontend (nginx) | backend | 8080 | да | `BACKEND_HOST=tsu-vps-service:8080` |
| prometheus | backend | 8080 | да | аннотации `prometheus.io/*` на поде |
| backend, postgres-backup | postgres | 5432 | да | Service `postgres`, пароль из Secret |
| grafana | prometheus, loki | 9090, 3100 | да | datasource (provisioning) |
| alloy | loki | 3100 | да | `loki.write` |
| Администратор | Kubernetes API | 6443 | да | kubeconfig, RBAC |

Права внутри кластера (RBAC):
- Prometheus: Role только на чтение `pods`, `services`, `endpoints` в namespace `vpshub`. Для метрик контейнеров (cAdvisor) ClusterRole на чтение `nodes` и `nodes/metrics`.
- Alloy: Role только на чтение `pods` и `pods/log` в namespace `vpshub`.

Разграничение хранилищ по нодам:
- Postgres и бэкапы размещены на разных нодах. CronJob бэкапа имеет `podAntiAffinity` против пода `postgres`, поэтому падение одной ноды не уничтожает и базу, и копии.

## 4. Подтверждение доступности приложения

Выполнено с машины вне кластера.

```bash
kubectl -n vpshub get pods -o wide
kubectl -n vpshub get svc
kubectl -n vpshub get ingress
curl -i http://<IP>/
curl -i http://<IP>/logic/rate
curl -I http://<IP>/grafana/
```

Ожидаемо: все поды `Running`, ответы `200` (Grafana может отвечать `302` на страницу логина).

**Все поды в статусе `Running`:**

![Список подов](docs/img/pods.png)

**Ingress с путями `/` и `/grafana`:**

![Ingress](docs/img/ingress.png)

**Приложение открывается в браузере:**

![Приложение в браузере](docs/img/app-browser.png)

**Дашборд Grafana:**

![Дашборд Grafana](docs/img/grafana-dashboard.png)

## 5. Подтверждение закрытого внешнего доступа к БД

**5.1. У БД нет внешних точек входа**

```bash
kubectl -n vpshub get svc postgres
kubectl -n vpshub get ingress
kubectl get svc -A | grep -E "NodePort|LoadBalancer"
kubectl -n vpshub get pods -o jsonpath='{range .items[*]}{.metadata.name}{" "}{.spec.containers[*].ports[*].hostPort}{"\n"}{end}'
```

Ожидаемо: у `postgres` тип `ClusterIP`, нет `EXTERNAL-IP`, в Ingress нет БД, ни одного NodePort на БД, `hostPort` у postgres пустой.

![Service postgres: ClusterIP, без EXTERNAL-IP](docs/img/db-svc.png)

**5.2. Порт БД закрыт снаружи**

С машины вне кластера, для каждой ноды:

```bash
nc -zv -w3 rtk.master-node-1 5432
nc -zv -w3 rtk.worker-node-1 5432
nc -zv -w3 rtk.worker-node-2 5432
```

Ожидаемо: `Connection refused`, `timed out` или `closed|filtered`.

![Порт 5432 закрыт на всех нодах](docs/img/db-port-closed.png)

**5.3. Внутренние сервисы не торчат через nginx**

```bash
curl -i http://<IP>/metrics
```

Ожидаемо: не метрики Prometheus, а HTML фронтенда или `404`.

![/metrics не отдаётся наружу](docs/img/metrics-not-exposed.png)

**5.4. БД доступна изнутри кластера**

```bash
kubectl -n vpshub run nettest --rm -it --restart=Never \
  --image=postgres:16-alpine -- pg_isready -h postgres -p 5432
```

Ожидаемо: `accepting connections`. Это показывает, что БД работает и закрыта именно от внешних клиентов.

![pg_isready изнутри кластера](docs/img/db-internal-ok.png)

## 6. Известные ограничения

- **Нет аутентификации в API.** Роли пользователей (`administrator`, `auth_user`, `user`) хранятся в БД, но не проверяются: любой, кто достучался до `/logic/`, может читать и создавать данные. Защита: ограничение внешних путей. В проде: токены (JWT), проверка роли в обработчиках, rate limiting на Ingress.
- **NetworkPolicy не используются.** Внутри кластера любой под может обратиться к любому Service. БД защищена паролем и отсутствием внешнего пути. В проде: default deny и точечные разрешения.
- **Трафик до Ingress идёт по HTTP** (TLS не настроен), включая вход в Grafana. В проде: cert-manager и Let's Encrypt, редирект с HTTP на HTTPS.
- **Хранилище `local-path`**: тома привязаны к нодам, при потере ноды данные на ней недоступны. Бэкапы лежат внутри кластера, в проде их выносят в объектное хранилище.