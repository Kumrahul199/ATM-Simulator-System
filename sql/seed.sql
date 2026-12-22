-- Demo accounts. FOR DEMONSTRATION ONLY - the PINs below are public.
--
--   Card number          PIN   Holder        Opening balance
--   4111 1111 1111 1111  1234  Asha Verma    Rs. 25,000.00
--   4222 2222 2222 2222  4321  Rohan Mehta   Rs.  8,500.00
--   4333 3333 3333 3333  2468  Priya Nair    Rs. 1,20,000.00
--
-- The pin_hash values were generated with `./build/atm --hash-pin <PIN>`
-- (PBKDF2-HMAC-SHA256, 50,000 iterations, random 16-byte salt).

USE atm_db;

INSERT INTO accounts (card_number, holder_name, pin_hash, balance_paise) VALUES
  ('4111111111111111', 'Asha Verma',
   'pbkdf2_sha256$50000$caa9ae546e39e678f439466174d885e2$42277e438bd8d552aa01ffb2c59982ae42384d622fdafa9f7b89ec2774ea7f86',
   2500000),
  ('4222222222222222', 'Rohan Mehta',
   'pbkdf2_sha256$50000$db8d6f0e300069cc4ad7a5e09e6463e0$71c5f6521d8cac2b632c00390648381dbef759eb2633aaa1726fe3bd7163c9d1',
   850000),
  ('4333333333333333', 'Priya Nair',
   'pbkdf2_sha256$50000$6cfe8e7b7ff3bfb803574c5e985192d1$c0f08b0147824134980ea26bf74b3db4314e0a22812f3e493e01c3905c2a9f2f',
   12000000);
