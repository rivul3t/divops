# Инструкция администратора

## 1. Общие сведения

Кластер: k3s (3 ноды), рабочий namespace: `vpshub`.

Каталоги манифестов: `k8s/` (приложение) и `k8s/monitoring/` (мониторинг), сборка и применение выполняются через `kustomize`.

Точка входа: `Traefik Proxy` (`:80`), маршрутизирующий трафик на `Nginx Web Server` (`:80`) и `Grafana Dashboard` (`:3000`).

Секреты в кластере: `postgres.env` и `grafana.env`.

## 2. Развертывание кластера

Подготовка осуществляется через официальную ансибл-роль k3s. Перед развертыванием необходимо сконфигурировать invetory файл для ансибла(infra/ansible/inventory/hosts.yml) - создать список серверов, на которых будет установлен кластер. Для корректной работы необходимо, чтобы на хостах был доступ к sudo без пароля, а также лежал публичный ключ устройства с которго будет запускать плейбук. Пользователь от которого будет исполняться плейбук, путь до приватного ключа и другие параметры при необходимости задаются и изменяются в infra/ansible/ansible.cfg

```
ansible-playbook infra/ansible/site.yml
```

## 3. Развёртывание и обновление

### 3.1. Применение манифестов

```bash
kubectl kustomize --load-restrictor LoadRestrictionsNone k8s | kubectl apply -f -
```

### 3.2. Статус, перезапуск и откат

```bash
kubectl -n vpshub rollout status deployment/nginx
kubectl -n vpshub rollout status deployment/frontend
kubectl -n vpshub rollout status deployment/backend
```

```bash
kubectl -n vpshub rollout restart deployment/<имя-деплоймента>
kubectl -n vpshub rollout undo deployment/<имя-деплоймента>
```


## 4. Логи и мониторинг

### 4.1. Команды kubectl

```bash
kubectl -n vpshub logs -l app=nginx --tail=100
kubectl -n vpshub logs -l app=frontend --tail=100
kubectl -n vpshub logs -l app=backend --tail=100
kubectl -n vpshub logs -l app=postgres --tail=100
```

```bash
kubectl -n vpshub get events --sort-by='.lastTimestamp'
kubectl -n vpshub describe pod <имя-пода>
```

### 4.2. Grafana, Prometheus и Loki

`Grafana Dashboard` (`:3000`) доступна через `Traefik Proxy` по пути `/grafana`.

Метрики собирает `Prometheus` (`:9090`), в том числе с `Node Exporter` (`:9100`).

Логи собирает `Alloy` (`:12345`) и отправляет в `Loki` (`:3100`); просмотр доступен в разделе *Explore* по `{namespace="vpshub"}`.

## 5. Резервное копирование и восстановление БД

### 5.1. Ручной запуск бэкапа

```bash
kubectl -n vpshub create job --from=cronjob/postgres-backup manual-backup-$(date +%Y%m%d-%H%M)
kubectl -n vpshub get jobs
kubectl -n vpshub logs job/manual-backup-<метка-времени>
```

Бэкап создаётся в формате custom (`pg_dump -Fc`), файлы называются `vpshub-<дата-время>.dump`. Сжатие встроенное, отдельно архивировать не нужно.

### 5.2. Восстановление из дампа

1. Остановить приложение, чтобы оно не писало в БД во время восстановления:

```bash
kubectl -n vpshub scale deployment/backend --replicas=0
```

2. Поднять вспомогательный под. `k8s/helper.yaml` - манифест пода, который монтирует PVC `postgres-backup`:

```bash
kubectl -n vpshub apply -f k8s/helper.yaml
kubectl -n vpshub wait --for=condition=Ready pod/backup-helper
kubectl -n vpshub exec backup-helper -- ls -lh /backup   # список бэкапов
```

3. Скопировать нужный дамп на локальную машину и удалить helper:

```bash
kubectl -n vpshub cp backup-helper:/backup/vpshub-20261111-030000.dump ./service.dump
kubectl -n vpshub delete pod backup-helper
```

4. Загрузить дамп в под Postgres и восстановить:

```bash
kubectl -n vpshub cp ./service.dump <pod-postgres>:/tmp/backup.dump
kubectl -n vpshub exec -it <pod-postgres> -- \
  pg_restore -U postgres -d service_db --clean --if-exists -j 4 --exit-on-error /tmp/backup.dump
kubectl -n vpshub exec <pod-postgres> -- rm -f /tmp/backup.dump
```

5. Запустить приложение:

```bash
kubectl -n vpshub scale deployment/backend --replicas=1
kubectl -n vpshub rollout status deployment/backend
```

## 6. Проверка сетевой изоляции

```bash
kubectl -n vpshub get svc
kubectl -n vpshub get ingress
```