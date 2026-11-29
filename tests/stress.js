import http from 'k6/http';
import { check, sleep } from 'k6';

const BASE = __ENV.BASE;
const H = { headers: { 'Content-Type': 'application/json' } };

export const options = {
  scenarios: {
    // лёгкие ручки: ступени RPS до отказа
    light: {
      executor: 'ramping-arrival-rate',
      startRate: 20, timeUnit: '1s',
      preAllocatedVUs: 200, maxVUs: 2000,
      stages: [
        { target: 50,  duration: '2m' },
        { target: 150, duration: '2m' },
        { target: 300, duration: '2m' },
        { target: 600, duration: '3m' },
        { target: 0,   duration: '1m' },
      ],
      exec: 'light',
    },
    // тяжёлая ручка: 6000 строк за запрос
    heavy: {
      executor: 'ramping-arrival-rate',
      startRate: 1, timeUnit: '1s',
      preAllocatedVUs: 50, maxVUs: 500,
      stages: [
        { target: 5,  duration: '3m' },
        { target: 20, duration: '5m' },
        { target: 0,  duration: '2m' },
      ],
      exec: 'heavy',
    },
    // запись
    writes: {
      executor: 'constant-arrival-rate',
      rate: 20, timeUnit: '1s', duration: '10m',
      preAllocatedVUs: 50, maxVUs: 300, exec: 'writes',
    },
  },
  // пороги только для отчёта, тест при них не прерывается
  thresholds: {
    'http_req_failed':   ['rate<0.05'],
    'http_req_duration': ['p(95)<1000'],
  },
};

export function setup() {
  const ids = (p) => http.get(`${BASE}${p}`).json().map((x) => x.id);
  return { users: ids('/logic/user'), vms: ids('/logic/vm'), rates: ids('/logic/rate') };
}
const pick = (a) => a[Math.floor(Math.random() * a.length)];
const ok = (r) => check(r, { ok: (x) => [200, 201, 404].includes(x.status) });

export function light(d) {
  const r = Math.random();
  let res;
  if (r < 0.4)      res = http.get(`${BASE}/logic/user/${pick(d.users)}`);
  else if (r < 0.8) res = http.get(`${BASE}/logic/vm/${pick(d.vms)}`);
  else              res = http.get(`${BASE}/logic/rate`);
  ok(res);
}

export function heavy() {
  ok(http.get(`${BASE}/logic/vm`, { timeout: '30s' }));
  ok(http.get(`${BASE}/logic/user`, { timeout: '30s' }));
}

export function writes(d) {
  const r = Math.random();
  let res;
  if (r < 0.5) {
    res = http.post(`${BASE}/logic/user`, JSON.stringify({
      email: `st-${__VU}-${__ITER}-${Date.now()}@example.com`,
      password: 'x', role: 'user' }), H);
  } else if (r < 0.9) {
    res = http.post(`${BASE}/logic/vm`, JSON.stringify({
      user_id: pick(d.users), rate_type: pick(d.rates),
      address: `172.${__VU % 250}.${__ITER % 250}.${Date.now() % 250}-${Math.random()}`,
      password: 'x' }), H);
  } else {
    res = http.del(`${BASE}/logic/vm/${pick(d.vms)}`);
  }
  ok(res);
}