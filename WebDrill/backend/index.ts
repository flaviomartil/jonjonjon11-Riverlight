import { router, json, error } from '@appdeploy/sdk';
import {
  read,
  change,
  valid,
  view,
  subscribe,
  leave,
} from './realtime-subscribers';

export const handler = router({
  'GET /api/_healthcheck': [async () => json({ message: 'Success' })],

  'GET /api/courts/:id': [
    async ({ params }) => {
      const id = params.id;
      if (!valid(id)) return error('Invalid link', 400);
      const court = await read(id);
      return json(court ? view(court) : { rev: 0, players: [], round: 0 });
    },
  ],

  'POST /api/subscriptions': [async ({ body }) => subscribe(body)],
  'POST /api/subscriptions/remove': [async ({ body }) => leave(body)],
  'POST /api/move': [async ({ body }) => change(body)],
});
